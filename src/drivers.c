#include <string.h>
#ifdef __clang__
#pragma clang diagnostic ignored                                               \
    "-Wgnu-statement-expression-from-macro-expansion"
#endif

#include "aids.h"
#include "globals.h"
#include "drivers.h"
#include <lauxlib.h>
#include <lua.h>

#define CALL(L, ref, nargs, nresults)                                          \
    ({                                                                         \
        int _top = lua_gettop(L) - (nargs);                                    \
        lua_rawgeti(L, LUA_REGISTRYINDEX, ref);                                \
        lua_insert(L, _top + 1);                                               \
        int _status = lua_pcall(L, nargs, LUA_MULTRET, 0);                     \
        *(nresults) = lua_gettop(L) - _top;                                    \
        _status;                                                               \
    })

void call_and_append_cmd(lua_State* L, CommandBuilder* cmd, int i, int nargs) {
    int nresults;
    int status = CALL(L, i, nargs, &nresults);
    assert(status == LUA_OK, "[Error]: Lua: %s\n", lua_tostring(L, -1));
    for (int i = 0; i < nresults; i++) {
        const char* l = luaL_checkstring(L, -nresults + i);
        command_arg_cstr(cmd, l);
    }
    lua_pop(L, nresults);
}

void call_and_append_strings(lua_State* L, Strings* strs, int i, int nargs) {
    lua_rawgeti(L, LUA_REGISTRYINDEX, i);
    lua_insert(L, -(nargs + 1));
    int status = lua_pcall(L, nargs, 1, 0);
    assert(status == LUA_OK, "[Error]: Lua: %s\n", lua_tostring(L, -1));

    luaL_checktype(L, -1, LUA_TTABLE);

    size_t len = lua_rawlen(L, -1);

    for (size_t i = 1; i <= len; i++) {
        lua_geti(L, -1, (lua_Integer)i);
        const char* value = luaL_checkstring(L, -1);
        da_append(strs, strdup(value));
        lua_pop(L, 1);
    }

    lua_pop(L, 1);
}

CommandBuilder make_compiler(Allocator* alloc, Driver* driver) {
    return command_create(alloc, driver->command_to_use);
}

// if it returns a bool its optional

CommandBuilder ar(lua_State* L, Driver* driver, const char* output) {
    lua_pushstring(L, output);
    auto alloc = &DEFAULT_ALLOCATOR;
    Strings s = {};
    da_init(&s, alloc);
    call_and_append_strings(L, &s, driver->ar, 1);
    const char* st = da_remove_ordered(&s, 0);
    CommandBuilder cmd = command_create(alloc, st); 
    da_foreach(i, &s) {
        const char* arg = *i;
        command_arg_cstr(&cmd, arg);
    }
    da_free_call(&s, d, free((void*)*d););
    return cmd;
}

void add_shared(lua_State* L, Driver* driver, CommandBuilder* cmd) {
    call_and_append_cmd(L, cmd, driver->shared, 0);
}

bool deps_parse(lua_State* L, Driver* driver, Strings* includes,
                const char* path) {
    if (driver->deps_parse == LUA_NOREF)
        return false;
    lua_pushstring(L, path);
    call_and_append_strings(L, includes, driver->deps_parse, 1);
    return true;
}
bool dep_name(lua_State* L, Driver* driver, const char* output, char** name) {
    if (driver->dep_name == LUA_NOREF)
        return false;

    lua_rawgeti(L, LUA_REGISTRYINDEX, driver->dep_name);
    lua_pushstring(L, output);

    int status = lua_pcall(L, 1, 1, 0);
    if (status != LUA_OK)
        return lua_error(L);

    const char* result = luaL_checkstring(L, -1);
    *name = strdup(result);

    lua_pop(L, 1);

    return *name != NULL;
}

bool add_deps(lua_State* L, Driver* driver, CommandBuilder* cmd,
              const char* output) {
    if (driver->deps == LUA_NOREF)
        return false;
    lua_pushstring(L, output);
    call_and_append_cmd(L, cmd, driver->deps, 1);
    return true;
}

void add_compile(lua_State* L, Driver* driver, CommandBuilder* cmd) {
    call_and_append_cmd(L, cmd, driver->compile, 0);
}
void add_include(lua_State* L, Driver* driver, CommandBuilder* cmd,
                 const char* include) {
    lua_pushstring(L, include);
    call_and_append_cmd(L, cmd, driver->include, 1);
}
void add_define(lua_State* L, Driver* driver, CommandBuilder* cmd,
                const char* name, const char* value) {
    lua_pushstring(L, name);
    lua_pushstring(L, value);
    call_and_append_cmd(L, cmd, driver->define, 2);
}
bool add_optimize(lua_State* L, Driver* driver, CommandBuilder* cmd,
                  int level) {
    if (driver->optimize == LUA_NOREF)
        return false;
    lua_pushinteger(L, level);
    call_and_append_cmd(L, cmd, driver->optimize, 1);
    return true;
}
bool add_debug_info(lua_State* L, Driver* driver, CommandBuilder* cmd) {
    if (driver->debug_info == LUA_NOREF)
        return false;
    call_and_append_cmd(L, cmd, driver->debug_info, 0);
    return true;
}

bool add_sanitize(lua_State* L, Driver* driver, CommandBuilder* cmd) {
    if (driver->sanitize == LUA_NOREF)
        return false;
    call_and_append_cmd(L, cmd, driver->sanitize, 0);
    return true;
}
bool add_standard(lua_State* L, Driver* driver, CommandBuilder* cmd,
                  const char* standard) {
    if (driver->standard == LUA_NOREF)
        return false;
    lua_pushstring(L, standard);
    call_and_append_cmd(L, cmd, driver->standard, 1);
    return true;
}
void add_output(lua_State* L, Driver* driver, CommandBuilder* cmd,
                const char* path) {
    lua_pushstring(L, path);
    call_and_append_cmd(L, cmd, driver->output, 1);
}
void add_link(lua_State* L, Driver* driver, CommandBuilder* cmd,
              const char* name, LinkType type) {
    lua_pushstring(L, name);
    lua_pushinteger(L, type);
    call_and_append_cmd(L, cmd, driver->link, 2);
}
void add_search_link(lua_State* L, Driver* driver, CommandBuilder* cmd,
                     const char* path) {
    lua_pushstring(L, path);
    call_and_append_cmd(L, cmd, driver->search_link, 1);
}
