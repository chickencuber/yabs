#include <ctype.h>
#define AIDS_IMPLEMENTATION
#define AIDS_CLI_IMPLEMENTATION
#define AIDS_FS_IMPLEMENTATION
#define AIDS_SILENT_COMMAND
#ifndef VERSION
#define VERSION "error"
#endif
#include "aids.h"
#include "aids_cli.h"
#include "aids_fs.h"
#include "drivers.h"
#include "lua_funcs.h"
#include "yabs_core.h"

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <stdio.h>
#include <string.h>

#include "globals.h"

#ifdef _WIN32
#define SYSTEM_OBJECT ".obj"
#define SYSTEM_STATIC ".lib"
#define SYSTEM_SHARED ".dll"
#define SYSTEM_EXECUTABLE ".exe"

#elif defined(__APPLE__)
#define SYSTEM_OBJECT ".o"
#define SYSTEM_STATIC ".a"
#define SYSTEM_SHARED ".dylib"
#define SYSTEM_EXECUTABLE ""

#elif defined(__linux__)
#define SYSTEM_OBJECT ".o"
#define SYSTEM_STATIC ".a"
#define SYSTEM_SHARED ".so"
#define SYSTEM_EXECUTABLE ""

#else
#error Unsupported platform
#endif

#ifdef _WIN32
#include <io.h>
#define ACCESS _access
#define EXECUTABLE(path) (ACCESS(path, 0) == 0)
#define PATH_SEPARATOR ';'
#define DIR_SEPARATOR '\\'
#else
#include <unistd.h>
#define EXECUTABLE(path) (access(path, X_OK) == 0)
#define PATH_SEPARATOR ':'
#define DIR_SEPARATOR '/'
#endif

const char* user_bin_prefix() {
#ifdef _WIN32
    BOOL is_admin = FALSE;
    SID_IDENTIFIER_AUTHORITY authority = SECURITY_NT_AUTHORITY;
    PSID admin_group = NULL;

    if (AllocateAndInitializeSid(&authority, 2, SECURITY_BUILTIN_DOMAIN_RID,
                                 DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0,
                                 &admin_group)) {
        CheckTokenMembership(NULL, admin_group, &is_admin);
        FreeSid(admin_group);
    }

    if (is_admin)
        return "C:/Program Files";

    const char* path = getenv("LOCALAPPDATA");
    return path ? path : "";

#else
    if (geteuid() == 0)
        return "/usr/local/bin";

    static char path[4096];
    const char* home = getenv("HOME");

    if (!home)
        return "";

    snprintf(path, sizeof(path), "%s/.local/bin", home);
    return path;
#endif
}

bool commandExists(const char* command) {
    if (command == NULL) {
        return false;
    }
    const char* path = getenv("PATH");
    if (!path)
        return false;

    char* paths = strdup(path);
    if (!paths)
        return false;

    bool found = false;
    char* save = NULL;

    for (char* dir = strtok_r(paths, (char[]){PATH_SEPARATOR, 0}, &save); dir;
         dir = strtok_r(NULL, (char[]){PATH_SEPARATOR, 0}, &save)) {

        char full_path[4096];
        snprintf(full_path, sizeof(full_path), "%s%c%s", dir, DIR_SEPARATOR,
                 command);

        if (EXECUTABLE(full_path)) {
            found = true;
            break;
        }
    }

    free(paths);
    return found;
}

void run_embed(const char* in, const char* out, const char* name) {
    FILE* input = fopen(in, "r");
    FILE* header = fopen(out, "w");
    assert(input != NULL, "file '%s' doesn't exist\n", name);
    fprintf(header,
            "#pragma once\n"
            "static char %s_bytes[] = {",
            name);
    int byte;
    while ((byte = fgetc(input)) != EOF) {
        fprintf(header, "0x%02X,", (unsigned char)byte);
    }
    char* upper = strdup(name);

    for (char* p = upper; *p; p++)
        *p = (char)toupper((unsigned char)*p);

    fprintf(header,
            "\n};\n"
            "#define %s_SIZE (sizeof(yabs_core_bytes))\n",
            upper);
    free(upper);

    fclose(input);
    fclose(header);
}

bool target_dir(const char* name) {
    if (!exists(name)) {
        directory_create(name);
        return true;
    } else {
        FileInfo info;
        file_stat(name, &info);
        assert(info.is_directory, "'%s' is not a directory", name);
        return false;
    }
}

// TASK(20261213-214326-519-n6-110f4ba7): give lua access to this
bool needs_rebuild(const char* output, Strings sources, bool dirty) {
    FileInfo out = {};
    if (dirty)
        return true;

    if (file_stat(output, &out) != 0)
        return true;
    da_foreach(source, &sources) {
        FileInfo src = {};
        if (file_stat(*source, &src) != 0)
            return true;
        if (src.modified_time > out.modified_time)
            return true;
    }
    return false;
}
bool needs_rebuild_c(const char* output, const char* source, bool dirty) {
    auto alloc = &DEFAULT_ALLOCATOR;
    if (dirty)
        return true;
    Strings s = {};
    da_init(&s, alloc);
    da_append(&s, source);
    bool out = needs_rebuild(output, s, dirty);
    da_free(&s);
    return out;
}

bool build_target(lua_State* L, Driver* driver, Targets* targets,
                  Config* config, const char* name, ArgList* args) {
    // stupid way to do this but im too lazy to do it the "right" way
#define print(...)                                                             \
    do {                                                                       \
        if (!target->hidden)                                                   \
            printf(__VA_ARGS__);                                               \
    } while (0)
    UNUSED(L);
    auto target = hm_get(targets, name);
    assert(target != NULL, "target '%s' doesn't exist\n", name);
    if (target->state == STATE_CLEAN) {
        print("[Info]: nothing to do with '%s'\n", name);
        return false;
    }
    // could break things, really only here so it doesn't shit itself
    if (target->state == STATE_BUILDING) {
        print("[WARN]: possible circular dependency\n");
        return false;
    }
    target->state = STATE_BUILDING;

    bool dirty = false;
    da_foreach(dependency, &target->depends) {
        dirty |= build_target(L, driver, targets, config, *dependency, NULL);
    }

    switch (target->type) {
    case TARGET_EMBED: {
        target->state = STATE_CLEAN;
        Embed embed = target->data.embed;
        assert(exists(embed.input), "file '%s' must exist\n", embed.input);
        if (needs_rebuild_c(embed.output, embed.input, dirty)) {
            run_embed(embed.input, embed.output, name);
            print("[Info]: embeded '%s'\n", name);
            return true;
        }
        return false;
    }
    case TARGET_DIR: {
        Dir dir = target->data.dir;
        target->state = STATE_CLEAN;
        bool t = target_dir(dir.dir_name);
        if (t)
            print("[Info]: made dir '%s'\n", name);
        return t;
    }
    case TARGET_OBJECT: {
        target->state = STATE_CLEAN;
        Object obj = target->data.object;
        bool deps_rebuild = false;
        char* output_name = NULL;
        if (!dirty) {
            if (dep_name(L, driver, obj.output, &output_name)) {
                Strings includes = {};
                da_init(&includes, &DEFAULT_ALLOCATOR);
                assert(
                    deps_parse(L, driver, &includes, output_name, obj.output),
                    "[Error]: deps_parse must exist in driver\n");
                deps_rebuild = needs_rebuild(obj.output, includes, false);
                da_free_call(&includes, it, { free((void*)*it); });
            }
        }
        if (needs_rebuild(obj.output, obj.sources, dirty || deps_rebuild)) {
            CommandBuilder cmd = make_compiler(&DEFAULT_ALLOCATOR, driver);
            add_compile(L, driver, &cmd);
            add_standard(L, driver, &cmd, project.standard);
            add_optimize(L, driver, &cmd, config->optimize);
            if (output_name != NULL)
                add_deps(L, driver, &cmd, output_name);
            free(output_name);
            if (config->debug_info)
                add_debug_info(L, driver, &cmd);
            da_foreach(def, &config->defines) {
                add_define(L, driver, &cmd, def->name, def->value);
            }
            da_foreach(include, &obj.includes) {
                add_include(L, driver, &cmd, *include);
            }
            da_foreach(source, &obj.sources) {
                command_arg_cstr(&cmd, *source);
            }
            add_output(L, driver, &cmd, obj.output);
            int status = command_run(&cmd);
            if (status != 0) {
                String s = command_string(&cmd, &DEFAULT_ALLOCATOR);
                panic("[Error]: '" STRING "' exited with %d\nexiting build\n",
                      FMTSTRING(&s), status);
            }
            command_destroy(&cmd);
            print("[Info]: made object '%s'\n", name);
            return true;
        }
        free(output_name);
        return false;
    }
    case TARGET_LINK_EXE: {
        target->state = STATE_CLEAN;
        LinkExe obj = target->data.link_exe;
        bool deps_rebuild = false;
        char* output_name = NULL;
        if (!dirty) {
            if (dep_name(L, driver, obj.output, &output_name)) {
                Strings includes = {};
                da_init(&includes, &DEFAULT_ALLOCATOR);
                assert(
                    deps_parse(L, driver, &includes, output_name, obj.output),
                    "[Error]: deps_parse must exist in driver\n");
                deps_rebuild = needs_rebuild(obj.output, includes, false);
                da_free_call(&includes, it, { free((void*)*it); });
            }
        }
        if (needs_rebuild(obj.output, obj.sources, dirty || deps_rebuild)) {
            CommandBuilder cmd = make_compiler(&DEFAULT_ALLOCATOR, driver);
            add_standard(L, driver, &cmd, project.standard);
            add_optimize(L, driver, &cmd, config->optimize);
            if (output_name != NULL)
                add_deps(L, driver, &cmd, output_name);
            free(output_name);
            if (config->debug_info)
                add_debug_info(L, driver, &cmd);
            if (config->sanitize)
                add_sanitize(L, driver, &cmd);
            da_foreach(def, &config->defines) {
                add_define(L, driver, &cmd, def->name, def->value);
            }
            da_foreach(include, &obj.includes) {
                add_include(L, driver, &cmd, *include);
            }
            da_foreach(library, &obj.libraries) {
                add_link(L, driver, &cmd, library->name, library->link);
            }
            da_foreach(source, &obj.sources) {
                command_arg_cstr(&cmd, *source);
            }
            add_output(L, driver, &cmd, obj.output);
            int status = command_run(&cmd);
            if (status != 0) {
                String s = command_string(&cmd, &DEFAULT_ALLOCATOR);
                panic("[Error]: '" STRING "' exited with %d\nexiting build\n",
                      FMTSTRING(&s), status);
            }
            command_destroy(&cmd);
            print("[Info]: made executable'%s'\n", name);
            return true;
        }
        free(output_name);
        return false;
    }
    case TARGET_COMMAND: {
        target->state = STATE_CLEAN;
        Command command = target->data.command;

        if (command.run_if_change && !dirty)
            return false;
        if (command.callback == LUA_NOREF) {
            print("[Info]: built %s\n", name);
            return true;
        }
        if (command.required_args > 0) {
            assert(args != NULL,
                   "a command that has arguments cant be a dependency of "
                   "another target: '%s'\n",
                   name);
            assert(args->len >= (size_t)command.required_args,
                   "not enough args provided, %d expected\n",
                   command.required_args);
        }
        lua_rawgeti(L, LUA_REGISTRYINDEX, command.callback);

        lua_createtable(L, 0, (int)command.args.len);

        da_foreach(arg, &command.args) {
            if (args != NULL && args->len > 0) {
                Str a = da_remove_ordered(args, 0);
                char* s = str_to_cstr(a, &DEFAULT_ALLOCATOR);
                lua_pushstring(L, s);
                FREE(&DEFAULT_ALLOCATOR, s);
            } else {
                lua_pushstring(L, arg->default_value);
            }
            lua_setfield(L, -2, arg->name);
        }

        assert(command.variadic || (args ? args->len == 0 : true),
               "too many arguments passed to '%s'\n", name);
        lua_createtable(L, args ? (int)args->len : 0, 0);

        if (args != NULL) {
            for (size_t i = 0; i < args->len; i++) {
                char* s = str_to_cstr(args->data[i], &DEFAULT_ALLOCATOR);
                lua_pushstring(L, s);
                FREE(&DEFAULT_ALLOCATOR, s);

                lua_rawseti(L, -2, (lua_Integer)i + 1);
            }
        }

        int status = lua_pcall(L, 2, 0, 0);
        assert(status == LUA_OK, "[Error]: Lua: %s\n", lua_tostring(L, -1));
        print("[Info]: built %s\n", name);

        return true;
    }
    default:
        panic("unknown target type in target '%s'\n", name);
    }
#undef printf
}

Driver* find_cc(Str cc) {
    auto alloc = &DEFAULT_ALLOCATOR;
    if (cc.len > 0) {
        int idx = -1;
        for (int i = 0; i < (int)driver_count; i++) {
            // TASK(20261213-160607-587-n6-e130b73b): make it handle when
            // driver->cpp is null
            if (project.cpp) {
                if (str_equal_cstr(cc, drivers[i].cpp)) {
                    idx = i;
                    break;
                }
            } else {
                if (str_equal_cstr(cc, drivers[i].command_name)) {
                    idx = i;
                    break;
                }
            }
        }
        assert(idx >= 0, "driver for '" STRING "' not found\n", FMTSTRING(&cc));
        assert(project.supported_compilers[idx],
               "compiler '" STRING "' not supported\n", FMTSTRING(&cc));
        char* s = str_to_cstr(cc, alloc);
        drivers[idx].command_to_use = s;
        return &drivers[idx];
    }

    for (int i = 0; i < (int)driver_count; i++) {
        if (!project.supported_compilers[i])
            continue;
        Driver* driver = &drivers[i];
        if (project.cpp) {
            if (commandExists(driver->cpp)) {
                driver->command_to_use = strdup(driver->cpp);
                return driver;
            }
        } else {
            if (commandExists(driver->command_name)) {
                driver->command_to_use = strdup(driver->command_name);
                return driver;
            }
        }
    }
    panic("no supported compiler available\n");
}

int main(int argc, char** argv) {
    auto parser = initArgParser(
        &DEFAULT_ALLOCATOR, "yabs", .desc = "a simple build system",
        "Subcommands:\n"
        "    clean: cleans the build\n"
        "    help: prints the project defined subcommands and configs\n"
        "    version: the version of yabs\n"
        "\n    project defined subcommands are defined in yabs.lua\n");
    argHelp(parser);
    Str* subcommand = argString(parser, "subcommand", "the chosen subcommand");
    ArgList* rest = argRest(
        parser, "rest",
        "the rest of the args, used for if the subcommand accepts args");
    Str* dir = argOption(parser, "directory", "C",
                         "the directory of the project", ".");
    Str* config = argOption(parser, "config", "c", "the chosen config");
    Str* cc = argOption(parser, "compiler", "p", "a compiler");
    parseArgs(parser, argc, argv);

    if (str_equal_cstr(*subcommand, "version")) {
        printf("yabs version %s\n", VERSION);
        freeArgParser(parser);
        return 0;
    }

    char* config_c = str_to_cstr(*config, &DEFAULT_ALLOCATOR);

    char* d = str_to_cstr(*dir, &DEFAULT_ALLOCATOR);
    char* s = pathJoinNormalize(&DEFAULT_ALLOCATOR, d, "yabs.lua");
    FREE(&DEFAULT_ALLOCATOR, d);
    assert(exists(s), "file %s doesn't exist\n", s);

    auto L = luaL_newstate();

    if (config->len > 0) {
        lua_pushstring(L, config_c);
        lua_setglobal(L, "CONFIG");
    }

    lua_pushstring(L, user_bin_prefix());
    lua_setglobal(L, "USER_BIN_PREFIX");

    lua_pushstring(L, SYSTEM_OBJECT);
    lua_setglobal(L, "SYSTEM_OBJECT");

    lua_pushstring(L, SYSTEM_STATIC);
    lua_setglobal(L, "SYSTEM_STATIC");

    lua_pushstring(L, SYSTEM_SHARED);
    lua_setglobal(L, "SYSTEM_SHARED");

    lua_pushstring(L, SYSTEM_EXECUTABLE);
    lua_setglobal(L, "SYSTEM_EXECUTABLE");

    lua_pushinteger(L, LINK_STATIC);
    lua_setglobal(L, "STATIC");

    lua_pushinteger(L, LINK_DYNAMIC);
    lua_setglobal(L, "DYNAMIC");
    luaL_openlibs(L);
    da_foreach(fn, &funcs) lua_register(L, fn->name, fn->func);
    luaL_loadbuffer(L, (const char*)yabs_core_bytes, YABS_CORE_SIZE,
                    "yabs_core.lua");
    int status = lua_pcall(L, 0, 1, 0);
    if (status != LUA_OK) {
        const char* error = lua_tostring(L, -1);
        fprintf(stderr, "Lua error in core: %s\n",
                error ? error : "unknown error");
        lua_pop(L, 1);
    } else {
        // Export returned table into Lua globals
        luaL_checktype(L, -1, LUA_TTABLE);

        lua_pushnil(L);
        while (lua_next(L, -2) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING) {
                lua_pushglobaltable(L);
                lua_pushvalue(L, -3); // key
                lua_pushvalue(L, -3); // value
                lua_settable(L, -3);
                lua_pop(L, 1); // global table
            }

            lua_pop(L, 1); // value
        }

        lua_pop(L, 1); // returned table
    }

    status = luaL_dofile(L, s);
    if (status != LUA_OK) {
        const char* error = lua_tostring(L, -1);
        fprintf(stderr, "Lua error: %s\n", error ? error : "unknown error");
        lua_pop(L, 1);
        FREE(&DEFAULT_ALLOCATOR, s);
        lua_close(L);
        FREE(&DEFAULT_ALLOCATOR, config_c);
        freeArgParser(parser);
        return 1;
    }
    assert(project.configs.len > 0, "at least one config must exist\n");
    // built in subcommands
    if (str_equal_cstr(*subcommand, "help")) {
        printf("use yabs -h or yabs --help for yabs builtin "
               "subcommands and flags\n");
        printf("Available subcommands:\n");
        auto entries = hm_entries(&project.targets, &DEFAULT_ALLOCATOR);
        da_foreach(entry, &entries) {
            auto key = entry->key;
            auto target = entry->value;
            if (target.hidden)
                continue;
            if (target.description)
                printf("    %s: %s\n", key, target.description);
            else
                printf("    %s\n", key);
        }

        printf("Available configs(defaults to '%s'):\n",
               project.default_config);
        da_foreach(entry, &project.configs) {
            if (entry->description)
                printf("    %s: %s\n", entry->name, entry->description);
            else
                printf("    %s\n", entry->name);
        }
        FREE(&DEFAULT_ALLOCATOR, s);
        da_free(&entries);
        lua_close(L);
        FREE(&DEFAULT_ALLOCATOR, config_c);
        freeArgParser(parser);
        return 0;
    } else if (str_equal_cstr(*subcommand, "clean")) {
        da_foreach(entry, &project.artifacts) {
            if (exists(entry->path)) {
                if (entry->is_dir) {
                    directory_remove(entry->path);
                } else {
                    remove(entry->path);
                }
            } else {
                log("[Debug]: artifact %s does not exist, skipping\n",
                    entry->path);
            }
        }
        // this makes me wish c had defer
        FREE(&DEFAULT_ALLOCATOR, s);
        FREE(&DEFAULT_ALLOCATOR, config_c);
        lua_close(L);
        freeArgParser(parser);
        return 0;
    }
    // find the compiler to use
    Driver* driver = find_cc(*cc);
    printf("[Info]: using compiler '%s'\n", driver->command_to_use);

    lua_getglobal(L, "CONFIG");
    const char* config_a = lua_tostring(L, -1);
    Config* config_s = NULL;
    lua_pop(L, 1);
    da_foreach(entry, &project.configs) {
        if (str_cmp(entry->name, config_a)) {
            config_s = entry;
            break;
        }
    }
    assert(config_s != NULL, "config '%s' must exists\n", config_a);

    char* subcommand_cstr = str_to_cstr(*subcommand, &DEFAULT_ALLOCATOR);
    // this is where we start building the project
    // flat dependency resolusion for now
    bool built = build_target(L, driver, &project.targets, config_s,
                              subcommand_cstr, rest);
    if (!built) {
        printf("[Info]: nothing to do\n");
    }

    FREE(&DEFAULT_ALLOCATOR, config_c);
    FREE(&DEFAULT_ALLOCATOR, subcommand_cstr);
    FREE(&DEFAULT_ALLOCATOR, s);
    lua_close(L);
    freeArgParser(parser);
    return 0;
}
