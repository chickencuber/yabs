#define AIDS_IMPLEMENTATION
#define AIDS_BUILD_IMPLEMENTATION
#define AIDS_CLI_IMPLEMENTATION
#define AIDS_FS_IMPLEMENTATION
#include "aids_fs.h"
#include "aids.h"
#include "aids_build.h"
#include "aids_cli.h"

int main(int argc, char** argv) {
    rebuild_yourself(argc, argv);
    return 0;
}
