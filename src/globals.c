#include "globals.h"
#include "aids.h"

Project project = {0};
Driver drivers[MAX_DRIVERS];
size_t driver_count = 0;

__attribute__((constructor)) void init_globals() {
    da_init(&project.configs, &DEFAULT_ALLOCATOR);
    hm_init(&project.targets, &DEFAULT_ALLOCATOR);
    da_init(&project.artifacts, &DEFAULT_ALLOCATOR);
}

__attribute__((destructor)) void destruct_globals() {
    da_free_call(&project.configs, d, { da_free(&d->defines); });

    for (size_t i; i < driver_count; i++) {
        FREE(&DEFAULT_ALLOCATOR, drivers[i].command_to_use);
    }
    hm_free_call(&project.targets, s, {
        auto d = &s->value;

        da_free(&d->depends);

        switch (d->type) {
        case TARGET_OBJECT:
            da_free(&d->data.object.sources);
            da_free(&d->data.object.includes);
            break;
        case TARGET_ARCHIVE:
            da_free(&d->data.object.sources);
            break;

        case TARGET_LINK_EXE:
            da_free(&d->data.link_exe.includes);
            da_free(&d->data.link_exe.sources);
            da_free(&d->data.link_exe.libraries);
            da_free(&d->data.link_exe.search_link);
            break;
        case TARGET_LINK_SHARED:
            da_free(&d->data.link_shared.includes);
            da_free(&d->data.link_shared.sources);
            da_free(&d->data.link_shared.libraries);
            da_free(&d->data.link_shared.search_link);
            break;
        case TARGET_COMMAND:
            da_free(&d->data.command.args);
            break;

        default:
            break;
        }
    });

    da_free(&project.artifacts);
}
