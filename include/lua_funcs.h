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

