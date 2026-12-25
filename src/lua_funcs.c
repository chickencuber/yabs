#include "lua_funcs.h"
#include "aids.h"
#include "aids_fs.h"

#ifdef __clang__
#pragma clang diagnostic ignored                                               \
    "-Wgnu-statement-expression-from-macro-expansion"
#endif

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

#include "globals.h"

#define hm_set_if_not(hm, k, v)                                                \
    do {                                                                       \
        if (hm_has(hm, k))                                                     \
            break;                                                             \
        hm_set(hm, k, v);                                                      \
    } while (0)

// not sure if this name actually describes what this does well
#define Optional(a, ...) a

#define LUA_CHECKSTRING_REF(index)                                             \
    ({                                                                         \
        const char* value = luaL_checkstring(L, index);                        \
        lua_pushvalue(L, index);                                               \
        luaL_ref(L, LUA_REGISTRYINDEX);                                        \
        value;                                                                 \
    })

#define LUA_VAL(table, name, type, required, ...)                              \
    ({                                                                         \
        lua_getfield(L, table, #name);                                         \
        __typeof__(luaL_check##type(L, -1)) value;                             \
        if (lua_isnil(L, -1)) {                                                \
            lua_pop(L, 1);                                                     \
            if (required)                                                      \
                return luaL_error(L, "missing required field '%s'", #name);    \
            value = Optional(__VA_ARGS__ __VA_OPT__(, ) NULL);                 \
        } else {                                                               \
            value = luaL_check##type(L, -1);                                   \
            lua_pop(L, 1);                                                     \
        }                                                                      \
        value;                                                                 \
    })

#define LUA_VAL_REF(index, key, type, required, ...)                           \
    ({                                                                         \
        lua_getfield(L, index, #key);                                          \
        const char* value = NULL;                                              \
        if (lua_isnil(L, -1)) {                                                \
            if (required)                                                      \
                luaL_error(L, "missing required field '" #key "'");            \
            lua_pop(L, 1);                                                     \
            value = Optional(__VA_ARGS__ __VA_OPT__(, ) NULL);                 \
        } else {                                                               \
            luaL_checktype(L, -1, LUA_TSTRING);                                \
            value = lua_tostring(L, -1);                                       \
            lua_pushvalue(L, -1);                                              \
            luaL_ref(L, LUA_REGISTRYINDEX);                                    \
            lua_pop(L, 1);                                                     \
        }                                                                      \
        value;                                                                 \
    })

// because luas c api decided it was a good idea to not have a function for this
bool luaL_checkboolean(lua_State* L, int index) {
    luaL_checktype(L, index, LUA_TBOOLEAN);
    return lua_toboolean(L, index);
}

#ifdef _WIN32
#include <direct.h>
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

bool path_chdir(const char* path) {
#ifdef _WIN32
    return _chdir(path) == 0;
#else
    return chdir(path) == 0;
#endif
}

char* path_getcwd() {
#ifdef _WIN32
    return _getcwd(NULL, 0);
#else
    return getcwd(NULL, 0);
#endif
}

// I know this shouldn't be here
char* pathJoinNormalize(Allocator* alloc, const char* a, const char* b) {
    size_t alen = strlen(a);
    size_t blen = strlen(b);

    if (b[0] == '/' || b[0] == '\\') {
        a = "";
        alen = 0;
    }

    char* joined = ALLOC(alloc, alen + blen + 2);
    if (!joined)
        return NULL;

    memcpy(joined, a, alen);

    size_t pos = alen;

    if (pos && joined[pos - 1] != '/' && joined[pos - 1] != '\\') {
        joined[pos++] = '/';
    }

    memcpy(joined + pos, b, blen);
    joined[pos + blen] = '\0';

    for (size_t i = 0; joined[i]; i++) {
        if (joined[i] == '\\')
            joined[i] = '/';
    }

    return joined;
}

static Strings lua_get_strings(lua_State* L, int table, const char* field) {
    Strings strings = {};

    lua_getfield(L, table, field);

    if (!lua_isnil(L, -1)) {
        luaL_checktype(L, -1, LUA_TTABLE);

        da_init(&strings, &DEFAULT_ALLOCATOR);

        int array = lua_absindex(L, -1);
        size_t len = lua_rawlen(L, array);

        for (size_t i = 1; i <= len; i++) {
            lua_rawgeti(L, array, (lua_Integer)i);

            const char* value = LUA_CHECKSTRING_REF(-1);
            da_append(&strings, value);

            lua_pop(L, 1);
        }
    }

    lua_pop(L, 1);
    return strings;
}

static int lua_get_libraries(lua_State* L, int table, Libraries* libraries) {
    *libraries = (Libraries){};

    lua_getfield(L, table, "libs");

    if (!lua_isnil(L, -1)) {
        luaL_checktype(L, -1, LUA_TTABLE);

        da_init(libraries, &DEFAULT_ALLOCATOR);

        int array = lua_absindex(L, -1);
        size_t len = lua_rawlen(L, array);

        for (size_t i = 1; i <= len; i++) {
            lua_rawgeti(L, array, (lua_Integer)i);

            if (!lua_istable(L, -1))
                return luaL_error(L, "libs must be a table of tables");

            int lib_table = lua_absindex(L, -1);

            lua_rawgeti(L, lib_table, 1);
            const char* lib_name = LUA_CHECKSTRING_REF(-1);
            lua_pop(L, 1);

            Library lib = {
                .name = lib_name,
                .link = (LinkType)LUA_VAL(lib_table, link, integer, false,
                                          LINK_DYNAMIC),
            };

            da_append(libraries, lib);
            lua_pop(L, 1);
        }
    }

    lua_pop(L, 1);
    return 0;
}

Funcs funcs = {};

// this macro is probably the worst way to register a function, but the only
// other way I know of to do this relies on ELF and Id like this to be cross
// platform
#define RegisterLua(name)                                                      \
    int lua_##name(lua_State* L);                                              \
    __attribute__((constructor(300))) void register_##name() {                 \
        da_append(&funcs, ((Func){lua_##name, #name}));                        \
    }                                                                          \
    int lua_##name(lua_State* L)

__attribute__((constructor(200))) void init() {
    da_init(&funcs, &DEFAULT_ALLOCATOR);
}

__attribute__((destructor)) void destruct(void) { da_free(&funcs); }

int getFunction(lua_State* L, const char* name, bool required) {
    lua_getfield(L, 1, name);

    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);

        if (required)
            return luaL_error(L, "missing required function '%s'", name);

        return LUA_NOREF;
    }

    luaL_checktype(L, -1, LUA_TFUNCTION);
    return luaL_ref(L, LUA_REGISTRYINDEX);
}

RegisterLua(project) {
    luaL_checktype(L, 1, LUA_TTABLE);

    if (project.called)
        return luaL_error(L, "project() may only be called once");

    lua_rawgeti(L, 1, 1);
    project.name = LUA_CHECKSTRING_REF(-1);
    lua_pop(L, 1);

    project.default_config = LUA_VAL_REF(1, default_config, string, true);
    lua_getglobal(L, "CONFIG");
    if (lua_isnil(L, -1)) {
        lua_pushstring(L, project.default_config);
        lua_setglobal(L, "CONFIG");
    }
    lua_pop(L, 1);
    project.standard = LUA_VAL_REF(1, standard, string, false, "c23");
    project.cpp = LUA_VAL(1, cpp, boolean, false, false);

    lua_getfield(L, 1, "supported_compilers");

    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);

        for (int i = 0; i < (int)driver_count; i++) {
            project.supported_compilers[i] = true;
        }
    } else if (!lua_istable(L, -1)) {
        return luaL_error(L, "supported_compilers must be a table");
    } else {
        int table = lua_absindex(L, -1);

        lua_pushnil(L);
        while (lua_next(L, table) != 0) {
            if (!lua_isinteger(L, -1)) {
                return luaL_error(
                    L, "supported_compilers must be a table of integers");
            }

            int compiler_index = (int)lua_tointeger(L, -1);

            if (compiler_index < 0 || compiler_index >= (int)driver_count) {
                return luaL_error(L, "invalid compiler index %d",
                                  compiler_index);
            }

            project.supported_compilers[compiler_index] = true;
            lua_pop(L, 1);
        }

        lua_pop(L, 1);
    }

    project.called = true;
    return 0;
}

RegisterLua(newDriver) {
    luaL_checktype(L, 1, LUA_TTABLE);

    if (project.called)
        return luaL_error(L, "newDriver should be before project");

    if (driver_count >= MAX_DRIVERS)
        return luaL_error(L, "too many drivers");

    lua_rawgeti(L, 1, 1);
    const char* name = LUA_CHECKSTRING_REF(-1);
    lua_pop(L, 1);

    log("[Debug]: added driver for %s\n", name);

    Driver driver = {
        .command_to_use = NULL,
        .command_name = name,
        .cpp = LUA_VAL_REF(1, cpp, string, false, NULL),
        .ar = getFunction(L, "ar", true),
        .shared = getFunction(L, "shared", true),
        .deps = getFunction(L, "deps", false),
        .dep_name = getFunction(L, "dep_name", false),
        .deps_parse = getFunction(L, "deps_parse", false),
        .compile = getFunction(L, "compile", true),
        .include = getFunction(L, "include", true),
        .define = getFunction(L, "define", true),
        .optimize = getFunction(L, "optimize", false),
        .standard = getFunction(L, "standard", false),
        .output = getFunction(L, "output", true),
        .link = getFunction(L, "link", true),
        .debug_info = getFunction(L, "debug_info", false),
        .sanitize = getFunction(L, "sanitize", false),
        .search_link = getFunction(L, "search_link", true),
    };

    lua_pushinteger(L, driver_count);
    drivers[driver_count++] = driver;

    return 1;
}

RegisterLua(config) {
    luaL_checktype(L, 1, LUA_TTABLE);

    if (!project.called)
        return luaL_error(L, "config() should be after project()");

    lua_rawgeti(L, 1, 1);
    const char* name = LUA_CHECKSTRING_REF(-1);
    lua_pop(L, 1);

    log("[Debug]: added config %s\n", name);

    Defines defines = {};
    da_init(&defines, &DEFAULT_ALLOCATOR);

    Config config = {
        .name = name,
        .optimize = (int)LUA_VAL(1, optimize, integer, false, 0),
        .description = LUA_VAL_REF(1, description, string, false),
        .debug_info = (bool)LUA_VAL(1, debug_info, boolean, false, false),
        .sanitize = (int)LUA_VAL(1, sanitize, boolean, false, false),
        .defines = defines,
    };

    lua_getfield(L, 1, "defines");

    if (!lua_isnil(L, -1)) {
        if (!lua_istable(L, -1)) {
            return luaL_error(L, "defines must be a table");
        }

        int table = lua_absindex(L, -1);

        lua_pushnil(L);
        while (lua_next(L, table) != 0) {
            const char* define_name;
            const char* define_value = NULL;

            if (lua_type(L, -2) == LUA_TSTRING) {
                // Map form: NAME = "value"
                define_name = lua_tostring(L, -2);

                if (!lua_isnil(L, -1)) {
                    if (lua_type(L, -1) != LUA_TSTRING) {
                        return luaL_error(
                            L, "define values must be strings or nil");
                    }

                    define_value = lua_tostring(L, -1);
                }
            } else if (lua_isinteger(L, -2)) {
                // Array form: "NAME"
                if (lua_type(L, -1) != LUA_TSTRING) {
                    return luaL_error(L, "array defines must contain strings");
                }

                define_name = lua_tostring(L, -1);
            } else {
                return luaL_error(L, "invalid defines table key");
            }

            if (define_value != NULL && define_value[0] == '\0') {
                define_value = NULL;
            }

            da_append(&config.defines,
                      ((Define){.name = define_name, .value = define_value}));

            lua_pop(L, 1);
        }

        lua_pop(L, 1);
    } else {
        lua_pop(L, 1);
    }

    da_append(&project.configs, config);
    return 0;
}

RegisterLua(addArtifact) {
    const char* path = LUA_CHECKSTRING_REF(1);
    bool is_dir = luaL_checkboolean(L, 2);

    log("[Debug]: added artifact %s\n", path);

    da_append(&project.artifacts, ((Artifact){.path = path, .is_dir = is_dir}));

    return 0;
}

RegisterLua(embed) {
    luaL_checktype(L, 1, LUA_TTABLE);

    lua_rawgeti(L, 1, 1);
    const char* name = LUA_CHECKSTRING_REF(-1);
    lua_pop(L, 1);

    log("[Debug]: added embed %s\n", name);

    const char* input = LUA_VAL_REF(1, input, string, true);
    const char* output = LUA_VAL_REF(1, output, string, true);

    Embed embed = {
        .input = input,
        .output = output,
    };

    lua_getfield(L, 1, "depends");

    Strings depends = lua_get_strings(L, 1, "depends");

    da_append(&project.artifacts,
              ((Artifact){.path = output, .is_dir = false}));

    hm_set_if_not(&project.targets, name,
                  ((Target){
                      .type = TARGET_EMBED,
                      .description = LUA_VAL_REF(1, description, string, false),
                      .hidden = LUA_VAL(1, hidden, boolean, false),
                      .data.embed = embed,
                      .depends = depends,
                  }));

    return 0;
}

RegisterLua(cc_object) {
    luaL_checktype(L, 1, LUA_TTABLE);

    lua_rawgeti(L, 1, 1);
    const char* name = LUA_CHECKSTRING_REF(-1);
    lua_pop(L, 1);

    log("[Debug]: added object target %s\n", name);

    const char* output = LUA_VAL_REF(1, output, string, true);

    Strings sources = lua_get_strings(L, 1, "sources");
    Strings includes = lua_get_strings(L, 1, "includes");
    Strings depends = lua_get_strings(L, 1, "depends");

    da_append(&project.artifacts,
              ((Artifact){.path = output, .is_dir = false}));

    hm_set_if_not(&project.targets, name,
                  ((Target){
                      .type = TARGET_OBJECT,
                      .description = LUA_VAL_REF(1, description, string, false),
                      .hidden = LUA_VAL(1, hidden, boolean, false),
                      .depends = depends,
                      .data.object = ((Object){
                          .output = output,
                          .sources = sources,
                          .includes = includes,
                      }),
                  }));

    return 0;
}

RegisterLua(cc_archive) {
    luaL_checktype(L, 1, LUA_TTABLE);

    lua_rawgeti(L, 1, 1);
    const char* name = LUA_CHECKSTRING_REF(-1);
    lua_pop(L, 1);

    log("[Debug]: added archive target %s\n", name);

    const char* output = LUA_VAL_REF(1, output, string, true);

    Strings sources = lua_get_strings(L, 1, "sources");
    Strings depends = lua_get_strings(L, 1, "depends");

    da_append(&project.artifacts,
              ((Artifact){.path = output, .is_dir = false}));

    hm_set_if_not(&project.targets, name,
                  ((Target){
                      .type = TARGET_ARCHIVE,
                      .description = LUA_VAL_REF(1, description, string, false),
                      .hidden = LUA_VAL(1, hidden, boolean, false),
                      .depends = depends,
                      .data.archive = ((Archive){
                          .output = output,
                          .sources = sources,
                      }),
                  }));

    return 0;
}

RegisterLua(cc_executable) {
    luaL_checktype(L, 1, LUA_TTABLE);

    lua_rawgeti(L, 1, 1);
    const char* name = LUA_CHECKSTRING_REF(-1);
    lua_pop(L, 1);

    log("[Debug]: added executable target %s\n", name);

    Strings sources = lua_get_strings(L, 1, "sources");
    Strings depends = lua_get_strings(L, 1, "depends");
    Strings includes = lua_get_strings(L, 1, "includes");
    Strings search_link = lua_get_strings(L, 1, "search_link");
    Libraries libraries = {};

    const char* output = LUA_VAL_REF(1, output, string, true);
    lua_get_libraries(L, 1, &libraries);

    da_append(&project.artifacts,
              ((Artifact){.path = output, .is_dir = false}));

    hm_set_if_not(&project.targets, name,
                  ((Target){
                      .type = TARGET_LINK_EXE,
                      .description = LUA_VAL_REF(1, description, string, false),
                      .hidden = LUA_VAL(1, hidden, boolean, false),
                      .depends = depends,
                      .data.link_exe = ((LinkExe){
                          .output = output,
                          .sources = sources,
                          .libraries = libraries,
                          .search_link = search_link,
                          .includes = includes,
                      }),
                  }));

    return 0;
}

RegisterLua(cc_shared) {
    luaL_checktype(L, 1, LUA_TTABLE);

    lua_rawgeti(L, 1, 1);
    const char* name = LUA_CHECKSTRING_REF(-1);
    lua_pop(L, 1);

    log("[Debug]: added executable target %s\n", name);

    Strings sources = lua_get_strings(L, 1, "sources");
    Strings depends = lua_get_strings(L, 1, "depends");
    Strings includes = lua_get_strings(L, 1, "includes");
    Strings search_link = lua_get_strings(L, 1, "search_link");
    Libraries libraries = {};

    const char* output = LUA_VAL_REF(1, output, string, true);
    lua_get_libraries(L, 1, &libraries);

    da_append(&project.artifacts,
              ((Artifact){.path = output, .is_dir = false}));

    hm_set_if_not(&project.targets, name,
                  ((Target){
                      .type = TARGET_LINK_SHARED,
                      .description = LUA_VAL_REF(1, description, string, false),
                      .hidden = LUA_VAL(1, hidden, boolean, false),
                      .depends = depends,
                      .data.link_exe = ((LinkExe){
                          .output = output,
                          .sources = sources,
                          .libraries = libraries,
                          .search_link = search_link,
                          .includes = includes,
                      }),
                  }));

    return 0;
}

RegisterLua(dir) {
    luaL_checktype(L, 1, LUA_TTABLE);

    lua_rawgeti(L, 1, 1);
    const char* name = LUA_CHECKSTRING_REF(-1);
    lua_pop(L, 1);

    log("[Debug]: added directory target %s\n", name);

    const char* dir_name = LUA_VAL_REF(1, dir, string, true);
    Strings depends = lua_get_strings(L, 1, "depends");

    da_append(&project.artifacts,
              ((Artifact){.path = dir_name, .is_dir = true}));

    hm_set_if_not(&project.targets, name,
                  ((Target){
                      .type = TARGET_DIR,
                      .description = LUA_VAL_REF(1, description, string, false),
                      .hidden = LUA_VAL(1, hidden, boolean, false),
                      .depends = depends,
                      .data.dir = ((Dir){
                          .dir_name = dir_name,
                      }),
                  }));

    return 0;
}

RegisterLua(command) {
    luaL_checktype(L, 1, LUA_TTABLE);

    lua_rawgeti(L, 1, 1);
    const char* name = LUA_CHECKSTRING_REF(-1);
    lua_pop(L, 1);

    log("[Debug]: added command target %s\n", name);

    // Optional callback at index 2
    int callback = LUA_NOREF;

    lua_rawgeti(L, 1, 2);
    if (!lua_isnil(L, -1)) {
        luaL_checktype(L, -1, LUA_TFUNCTION);
        callback = luaL_ref(L, LUA_REGISTRYINDEX);
    } else {
        lua_pop(L, 1);
    }

    Strings depends = lua_get_strings(L, 1, "depends");

    bool variadic = LUA_VAL(1, variadic, boolean, false, false);
    bool run_if_change = LUA_VAL(1, run_if_change, boolean, false, false);

    Arguments args = {};
    lua_getfield(L, 1, "args");

    if (!lua_isnil(L, -1)) {
        luaL_checktype(L, -1, LUA_TTABLE);
        da_init(&args, &DEFAULT_ALLOCATOR);

        int table = lua_absindex(L, -1);
        size_t len = lua_rawlen(L, table);

        for (size_t i = 1; i <= len; i++) {
            lua_rawgeti(L, table, (lua_Integer)i);
            luaL_checktype(L, -1, LUA_TTABLE);

            int arg_table = lua_absindex(L, -1);

            lua_rawgeti(L, arg_table, 1);
            const char* arg_name = LUA_CHECKSTRING_REF(-1);
            lua_pop(L, 1);

            lua_rawgeti(L, arg_table, 2);
            const char* default_value = NULL;

            if (!lua_isnil(L, -1))
                default_value = LUA_CHECKSTRING_REF(-1);

            lua_pop(L, 1);

            da_append(&args, ((Argument){
                                 .name = arg_name,
                                 .default_value = default_value,
                             }));

            lua_pop(L, 1);
        }
    }

    lua_pop(L, 1);

    hm_set_if_not(
        &project.targets, name,
        ((Target){
            .type = TARGET_COMMAND,
            .description = LUA_VAL_REF(1, description, string, false),
            .hidden = LUA_VAL(1, hidden, boolean, false),
            .depends = depends,
            .data.command = ((Command){
                .callback = callback,
                .required_args = LUA_VAL(1, required, integer, false, 0),
                .variadic = variadic,
                .run_if_change = run_if_change,
                .args = args,
            }),
        }));

    return 0;
}

RegisterLua(pathJoin) {
    const char* a = luaL_checkstring(L, 1);
    const char* b = luaL_checkstring(L, 2);

    char* path = pathJoinNormalize(&DEFAULT_ALLOCATOR, a, b);

    if (!path)
        return luaL_error(L, "failed to allocate path");

    lua_pushstring(L, path);
    FREE(&DEFAULT_ALLOCATOR, path);
    return 1;
}

RegisterLua(fileName) {
    const char* path = luaL_checkstring(L, 1);
    const char* filename = path;

    for (const char* p = path; *p; p++) {
        if (*p == '/' || *p == '\\')
            filename = p + 1;
    }

    lua_pushstring(L, filename);
    return 1;
}

RegisterLua(dirName) {
    const char* path = luaL_checkstring(L, 1);
    const char* end = path;

    for (const char* p = path; *p; p++) {
        if (*p == '/' || *p == '\\')
            end = p;
    }

    if (end == path) {
        lua_pushstring(L, ".");
        return 1;
    }

    lua_pushlstring(L, path, (size_t)(end - path));
    return 1;
}

RegisterLua(removeExtension) {
    const char* path = luaL_checkstring(L, 1);
    const char* filename = path;

    // Find filename portion
    for (const char* p = path; *p; p++) {
        if (*p == '/' || *p == '\\')
            filename = p + 1;
    }

    // Find last extension separator
    const char* dot = NULL;
    for (const char* p = filename; *p; p++) {
        if (*p == '.')
            dot = p;
    }

    if (dot == filename)
        dot = NULL; // Don't treat dotfiles as extensions

    size_t len = dot ? (size_t)(dot - path) : strlen(path);

    lua_pushlstring(L, path, len);
    lua_pushstring(L, dot ? dot + 1 : "");

    return 2;
}

RegisterLua(run) {
    const char* executable = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);

    CommandBuilder cmd = command_create(&DEFAULT_ALLOCATOR, executable);

    // Arguments
    size_t len = lua_rawlen(L, 2);

    for (size_t i = 1; i <= len; i++) {
        lua_rawgeti(L, 2, (lua_Integer)i);

        const char* arg = luaL_checkstring(L, -1);
        command_arg_cstr(&cmd, arg);

        lua_pop(L, 1);
    }

    // Optional environment variables
    if (!lua_isnoneornil(L, 3)) {
        luaL_checktype(L, 3, LUA_TTABLE);

        lua_pushnil(L);
        while (lua_next(L, 3) != 0) {
            const char* key = luaL_checkstring(L, -2);
            const char* value = luaL_checkstring(L, -1);

            command_env_cstr(&cmd, key, value);

            lua_pop(L, 1);
        }
    }

    int status = command_run(&cmd);
    command_destroy(&cmd);

    lua_pushinteger(L, status);
    return 1;
}

#ifndef _WIN32
#include <sys/stat.h>
#endif

RegisterLua(install) {
    const char* source = luaL_checkstring(L, 1);
    const char* prefix = luaL_checkstring(L, 2);

    // Extract filename
    const char* filename = strrchr(source, '/');

#ifdef _WIN32
    const char* win_filename = strrchr(source, '\\');
    if (win_filename && (!filename || win_filename > filename))
        filename = win_filename;
#endif

    filename = filename ? filename + 1 : source;

    // Build destination path
    char* destination = pathJoinNormalize(&DEFAULT_ALLOCATOR, prefix, filename);
    char* temp =
        pathJoinNormalize(&DEFAULT_ALLOCATOR, prefix, ".yabs-install-tmp");

    // Ensure prefix exists
    if (!exists(prefix) && directory_create(prefix) != 0) {
        FREE(&DEFAULT_ALLOCATOR, temp);
        FREE(&DEFAULT_ALLOCATOR, destination);
        return luaL_error(L, "could not create install directory '%s'", prefix);
    }

    // Copy to temporary file
    if (file_copy(source, temp) != 0) {
        FREE(&DEFAULT_ALLOCATOR, temp);
        FREE(&DEFAULT_ALLOCATOR, destination);
        return luaL_error(L, "could not copy '%s'", source);
    }

#ifndef _WIN32
    struct stat st;
    if (stat(source, &st) != 0 || chmod(temp, st.st_mode & 07777) != 0) {
        remove(temp);
        FREE(&DEFAULT_ALLOCATOR, temp);
        FREE(&DEFAULT_ALLOCATOR, destination);
        return luaL_error(L, "could not preserve permissions for '%s'", source);
    }
#endif

    // Replace destination
    if (rename(temp, destination) != 0) {
        remove(temp);
        FREE(&DEFAULT_ALLOCATOR, temp);
        FREE(&DEFAULT_ALLOCATOR, destination);
        return luaL_error(L, "could not replace '%s'", destination);
    }

    log("[Info]: installed %s -> %s\n", source, destination);

    FREE(&DEFAULT_ALLOCATOR, temp);
    FREE(&DEFAULT_ALLOCATOR, destination);
    return 0;
}

RegisterLua(chdir) {
    const char* a = luaL_checkstring(L, 1);

    bool b = chdir(a);
    lua_pushboolean(L, b);
    return 1;
}

RegisterLua(getcwd) {
    char* path = path_getcwd();

    if (!path)
        return luaL_error(L, "failed to allocate path");

    lua_pushstring(L, path);
    FREE(&DEFAULT_ALLOCATOR, path);
    return 1;
}

RegisterLua(mkdir) {
    const char* a = luaL_checkstring(L, 1);
    int i = directory_create(a);
    lua_pushinteger(L, i);
    return 1;
}

RegisterLua(exists) {
    const char* a = luaL_checkstring(L, 1);
    bool i = exists(a);
    lua_pushboolean(L, i);
    return 1;
}

RegisterLua(commandExists) {
    const char* a = luaL_checkstring(L, 1);
    bool i = commandExists(a);
    lua_pushboolean(L, i);
    return 1;
}
