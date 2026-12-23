#pragma once
#include "aids.h"
#include "globals.h"
#include <lua.h>

CommandBuilder make_compiler(Allocator* alloc, Driver* driver);

// if it returns a bool its optional
CommandBuilder ar(lua_State* L, Driver* driver, const char* output);

void add_shared(lua_State* L, Driver* driver, CommandBuilder* cmd);

bool deps_parse(lua_State* L, Driver* driver, Strings* includes,
                const char* path);
bool dep_name(lua_State* L, Driver* driver, const char* output, char** name);
bool add_deps(lua_State* L, Driver* driver, CommandBuilder* cmd,
              const char* output);
void add_compile(lua_State* L, Driver* driver, CommandBuilder* cmd);
void add_include(lua_State* L, Driver* driver, CommandBuilder* cmd,
                 const char* include);
void add_define(lua_State* L, Driver* driver, CommandBuilder* cmd,
                const char* name,
                const char* value); // value is nullable
bool add_optimize(lua_State* L, Driver* driver, CommandBuilder* cmd, int level);
bool add_debug_info(lua_State* L, Driver* driver, CommandBuilder* cmd);
bool add_sanitize(lua_State* L, Driver* driver, CommandBuilder* cmd);
bool add_standard(lua_State* L, Driver* driver, CommandBuilder* cmd,
                  const char* standard);
void add_output(lua_State* L, Driver* driver, CommandBuilder* cmd,
                const char* path);
void add_link(lua_State* L, Driver* driver, CommandBuilder* cmd,
              const char* name, LinkType type);
void add_search_link(lua_State* L, Driver* driver, CommandBuilder* cmd,
                     const char* path);
