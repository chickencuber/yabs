#define AIDS_IMPLEMENTATION
#define AIDS_BUILD_IMPLEMENTATION
#define AIDS_CLI_IMPLEMENTATION
#define AIDS_FS_IMPLEMENTATION
#include "aids.h"
#include "aids_build.h"
#include "aids_cli.h"
#include "aids_fs.h"

#define BUILD "build/"
#define DEV "dev/"
#define RELEASE "release/"
#define SRC "src/"
#define INCLUDE "include/"

#define COMMON_CFLAGS                                                          \
    "-Wall", "-Wextra", "-Wpedantic", "-std=gnu23", "-Iinclude", "-c"

#define DEV_CFLAGS COMMON_CFLAGS, "-O0", "-ggdb3", "-DDEBUG"

#define RELEASE_CFLAGS COMMON_CFLAGS, "-O2", "-DNDEBUG"

int main(int argc, char** argv) {
    auto parser = initArgParser(&DEFAULT_ALLOCATOR, "aids-build");
    argHelp(parser);
    argString(parser, "subcommand", .desc = "run or clean or build");
    ArgList* rest = argRest(parser, "args", .desc = "commmand passthrough");
    Str* target = argOption(parser, "target", "t",
                            "the target it uses(r(release) or d(dev))", "r");
    bool* with_bear =
        argFlag(parser, "bear", "b",
                "run the command with bear to generate compile_commands.json");
    parseArgs(parser, argc, argv);
    bool release = false;
    if (str_equal_cstr(*target, "r")) {
        release = true;
    }
    assert(release || str_equal_cstr(*target, "d"),
           "unknown target " STRING "\n", FMTSTRING(target));
    bool run = false;
    if (strcmp(argv[1], "clean") == 0) {
        directory_remove(BUILD);
        freeArgParser(parser);
        return 0;
    } else if (strcmp(argv[1], "run") == 0) {
        run = true;
    } else if (strcmp(argv[1], "build") == 0) {
    } else {
        printf("Unknown command: %s\n", argv[1]);
        return 1;
    }
    if (*with_bear) {
        auto alloc = &DEFAULT_ALLOCATOR;
        auto cmd = command_create(alloc, "bear");
        command_arg_cstr(&cmd, "-a");
        command_arg_cstr(&cmd, "--");
        command_arg_cstr(&cmd, argv[0]);
        command_arg_cstr(&cmd, argv[1]);
        command_arg_cstr(&cmd, "-t");
        command_argf(&cmd, STRING, FMTSTRING(target));
        command_arg_cstr(&cmd, "--");
        da_foreach(s, rest) {
            String c = str_to_string(*s, alloc);
            command_arg(&cmd, c);
        }
        command_run(&cmd);
        command_destroy(&cmd);
        freeArgParser(parser);
        return 0;
    }
    rebuild_yourself(argc, argv);

    if (!exists(BUILD)) {
        directory_create(BUILD);
    }

    if (release) {
        if (!exists(BUILD "" RELEASE)) {
            directory_create(BUILD "" RELEASE);
        }
        build_cc(OBJECT(BUILD "" RELEASE "main"), SOURCES(SRC "main.c"), DEPS(),
                 FLAGS(RELEASE_CFLAGS), NULL);

        build_cc(EXECUTABLE(BUILD "" RELEASE "main"),
                 SOURCES(BUILD "" RELEASE "main.o"), DEPS(),
                 FLAGS("-llua", "-lm"), NULL);

    } else {
        if (!exists(BUILD "" DEV)) {
            directory_create(BUILD "" DEV);
        }

        build_cc(OBJECT(BUILD "" DEV "main"), SOURCES(SRC "main.c"), DEPS(),
                 FLAGS(DEV_CFLAGS), NULL);

        build_cc(EXECUTABLE(BUILD "" DEV "main"),
                 SOURCES(BUILD "" DEV "main.o"), DEPS(), FLAGS("-llua", "-lm"),
                 NULL);
    }

    if (run) {
        auto alloc = &DEFAULT_ALLOCATOR;
        CommandBuilder cmd;
        if (release) {
            cmd = command_create(alloc, EXECUTABLE(BUILD "" RELEASE "main"));
        } else {
            cmd = command_create(alloc, EXECUTABLE(BUILD "" DEV "main"));
        }
        da_foreach(s, rest) {
            String c = str_to_string(*s, alloc);
            command_arg(&cmd, c);
        }
        command_run(&cmd);
        command_destroy(&cmd);
    }
    freeArgParser(parser);
    return 0;
}
