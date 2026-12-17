# Yet Another Build System

## Building

First, compile the bootstrap executable:

```bash
gcc aids.c -o aids -I include
# or
clang aids.c -o aids -I include
```

Then use it to build and install YABS:

```bash
./aids run -- install
```

For a fully bootstrapped build, run:

```bash
yabs clean && yabs install
```
