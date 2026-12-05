#include <lua5.4/lauxlib.h>
#define AIDS_IMPLEMENTATION
#define AIDS_CLI_IMPLEMENTATION
#define AIDS_FS_IMPLEMENTATION
#include "aids.h"
#include "aids_cli.h"
#include "aids_fs.h"
#include "lua_funcs.h"

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <stdio.h>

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

int main(int argc, char** argv) {
    auto parser = initArgParser(
        &DEFAULT_ALLOCATOR, "yabs", .desc = "a simple build system",
        "Subcommands:\n"
        "    build: builds the project\n"
        "    run: runs the project\n"
        "    clean: cleans the build\n"
        "    help: prints the project defined subcommands\n"
        "    version: the version of yabs\n"
        "\n    project defined subcommands are defined in yabs.lua\n");
    argHelp(parser);
    Str* subcommand = argString(parser, "subcommand", "the chosen subcommand");
    Str* dir = argOption(parser, "directory", "C",
                         "the directory of the project", ".");
    parseArgs(parser, argc, argv);

    char* d = str_to_cstr(*dir, &DEFAULT_ALLOCATOR);
    char* s = pathJoinNormalize(&DEFAULT_ALLOCATOR, d, "yabs.lua");
    FREE(&DEFAULT_ALLOCATOR, d);
    assert(exists(s), "file %s doesn't exist\n", s);

    auto L = luaL_newstate();
    luaL_openlibs(L);
    da_foreach(fn, &funcs) lua_register(L, fn->name, fn->func);
    int status = luaL_dofile(L, s);
    if (status != LUA_OK) {
        const char* error = lua_tostring(L, -1);
        fprintf(stderr, "Lua error: %s\n", error ? error : "unknown error");
        lua_pop(L, 1);
    }

    FREE(&DEFAULT_ALLOCATOR, s);
    lua_close(L);
    freeArgParser(parser);
    return 0;
}
