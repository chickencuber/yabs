#pragma once

#include "aids.h"
#include <lua.h>

typedef struct Func Func;
struct Func {
    lua_CFunction func;
    const char* name;
};

typedef DA(Func) Funcs;

extern Funcs funcs;

bool luaL_checkboolean(lua_State* L, int index);

char* pathJoinNormalize(Allocator* alloc, const char* a, const char* b);

char* path_getcwd();

bool path_chdir(const char* path);

bool commandExists(const char* command);
