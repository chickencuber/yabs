#include "lua_funcs.h"
#include "aids.h"
#include "aids_fs.h"

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

#include <stdio.h>

Funcs funcs = {};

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

RegisterLua(project) {
    printf("project() was called!\n");
    return 0;
}
