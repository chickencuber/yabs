#pragma once
#include "aids.h"
#include <stdbool.h>
#include <stddef.h>

#ifdef DEBUG
#define log(...) printf(__VA_ARGS__)
#else
#define log(...) ((void)0)
#endif

#define MAX_DRIVERS 100

typedef enum LinkType {
    LINK_STATIC,
    LINK_DYNAMIC,
    LINK_BOTH, //only valid when selecting targets in the lua, not for actual linking
} LinkType;

typedef struct Define Define;
struct Define {
    const char* name;
    const char*
        value; // this is optional, if NULL then the define is just a flag
};

typedef DA(Define) Defines;

typedef struct Config Config;
struct Config {
    const char* name;
    int optimize;
    const char* description;
    bool debug_info;
    bool sanitize;
    Defines defines;
};

typedef DA(Config) Configs;

typedef DA(const char*) Strings;
typedef struct Library Library;
struct Library {
    const char* name;
    LinkType link;
};
typedef DA(Library) Libraries;
typedef struct Argument Argument;

struct Argument {
    const char* name;
    const char* default_value;
};

typedef DA(Argument) Arguments;
typedef struct Command Command;
struct Command {
    int callback;
    int required_args;
    bool variadic;
    bool run_if_change;
    Arguments args;
};

typedef struct Object Object;
struct Object {
    const char* output;
    Strings sources;
    Strings includes;
};

typedef struct Archive Archive;
struct Archive {
    const char* output;
    Strings sources;
};

typedef struct LinkExe LinkExe;
struct LinkExe {
    const char* output;
    Strings sources;
    Strings includes;
    Strings search_link;
    Libraries libraries;
};

typedef struct LinkShared LinkShared;
struct LinkShared {
    const char* output;
    Strings sources;
    Strings includes;
    Strings search_link;
    Libraries libraries;
};

typedef struct Dir Dir;
struct Dir {
    const char* dir_name;
};

typedef struct Embed Embed;
struct Embed {
    const char* input;
    const char* output;
};

typedef enum {
    TARGET_EMBED,
    TARGET_DIR,
    TARGET_OBJECT,
    TARGET_LINK_EXE,
    TARGET_COMMAND,
    TARGET_ARCHIVE,
    TARGET_LINK_SHARED,
} TargetType;

typedef enum {
    STATE_DIRTY,
    STATE_BUILDING,
    STATE_CLEAN,
} BuildState;

typedef struct Target Target;
struct Target {
    const char* description;
    bool hidden;
    BuildState state;
    Strings depends;
    TargetType type;
    union {
        Object object;
        LinkExe link_exe;
        Embed embed;
        Dir dir;
        Command command;
        Archive archive;
        LinkShared link_shared;
    } data;
};

typedef HM(const char*, Target) Targets;

typedef struct Artifact Artifact;
struct Artifact {
    const char* path;
    bool is_dir;
};
typedef DA(Artifact) Artifacts;

typedef struct Project Project;
struct Project {
    bool called;
    const char* name;
    const char* standard;
    const char* default_config;
    bool cpp; // defaults to false, if true then the project uses c++
    bool supported_compilers[MAX_DRIVERS];
    Configs configs;
    Targets targets;
    Artifacts artifacts;
};

typedef struct Driver Driver;
struct Driver {
    char* command_to_use; // filled later
    const char* command_name;
    const char* cpp; // if not proviced, compiler doesn't support c++ files
    int deps;
    int dep_name;
    int ar;
    int shared;
    int deps_parse;
    int compile;
    int include;
    int define;
    int optimize;
    int standard;
    int sanitize;
    int output;
    int link;
    int debug_info;
    int search_link;
};

extern Driver drivers[MAX_DRIVERS];
extern size_t driver_count;
extern Project project;
