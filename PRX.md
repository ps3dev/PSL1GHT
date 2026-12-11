# Building PRX modules

A PRX is a relocatable module that a running PS3 program loads with
`sysPrxLoadModule`, starts with `sysPrxStartModule` and then calls like a
library. PSL1GHT builds them with the normal toolchain plus three pieces:

- `lv2-prx-crt.o` and `lv2-prx.ld` (installed next to `lv2.ld`): the module's
  runtime object and linker script;
- `<sys/moduleexport.h>` and `<sys/prx_module.h>`: the module's identity, entry
  points and exports;
- `prxgen`: turns the linked ELF into a module, validates it, and reads its
  export table back out.

`samples/sys/prxload` is a complete example: a module (`module/`) and a program
that loads it and calls it. `templates/prx` is a starting point for a module.

## Quick start

1. Copy `templates/prx` to a new directory, for example `mymodule/`, and run
   `make`. It builds:
   - `mymodule.prx`: the module;
   - `libmymodule.a`: the stub library a program links to call the module.

   `make sprx` also builds `mymodule.sprx`, the signed module for consoles.
   There is no fake-signed module: see the warning below.

2. In the program that uses the module, link the stub library:

   ```make
   LIBS := -L$(CURDIR)/../mymodule -lmymodule -lrt -llv2
   ```

   then load, start and call the module:

   ```c
   #include <sys/prx.h>

   extern int mymodule_add(int a, int b);

   s32 modres;
   /* the module's full path; see step 3 */
   sysPrxId id = sysPrxLoadModule("/dev_hdd0/game/MYAPP0000/USRDIR/mymodule.sprx", 0, NULL);
   if (id >= 0 && sysPrxStartModule(id, 0, NULL, &modres, 0, NULL) >= 0)
       printf("%d\n", mymodule_add(2, 3));
   ```

   `modres` must not be NULL. The module's exports become callable once
   `sysPrxStartModule` returns.

3. Put the module's file next to the program. Which file to load:

   | Program | Module file to load |
   |---|---|
   | installed package (`EBOOT.BIN`) or `.self`, on a console | `.sprx` (tested on HEN) |
   | `.self` or `.fake.self`, in RPCS3 | `.sprx` |
   | raw `.elf` in RPCS3 (the sprxlinked copy in `build/`) | `.sprx`, or the raw `.prx` |

   A raw `.prx` loads only in RPCS3, and only from a raw `.elf`; a console
   refuses it with `0x80011148`.

   Load it by full path. On a console, `/app_home` (the program's directory in
   RPCS3) is not mapped for a game installed on the HDD: loading from it gives
   `0x80010006`, file not found. The directory in `argv[0]` works in both
   (`/dev_hdd0/game/<TITLEID>/USRDIR/` for an installed package);
   `samples/sys/prxload` shows how.

   > **Do not fake-sign a module.** Loading a fake-signed module
   > (`fself mymodule.prx mymodule.fake.sprx`) shut down a PS3 running HEN
   > (firmware 4.84, HEN 3.0.3) inside `sysPrxLoadModule`. The signed `.sprx`
   > from `make sprx` loads and runs on the same console. The build rules no
   > longer produce a fake-signed module.

## Writing a module

The module's identity and entry points, in C:

```c
#include <sys/moduleexport.h>

SYS_MODULE_INFO(mymodule, 0, 1, 0);   /* name, attributes, major, minor */
SYS_MODULE_START(mymodule_start);     /* optional */
SYS_MODULE_STOP(mymodule_stop);       /* optional */

int mymodule_start(size_t args, void *argp) { return SYS_PRX_RESIDENT; }
int mymodule_stop(size_t args, void *argp)  { return SYS_PRX_STOP_OK; }

int mymodule_add(int a, int b) { return a + b; }
```

- The name is at most 27 characters. `attribute`, `major` and `minor` must be
  integer literals.
- Without `SYS_MODULE_START`/`SYS_MODULE_STOP`, defaults that return
  `SYS_PRX_RESIDENT` / `SYS_PRX_STOP_OK` are used. A `module_start` that
  returns anything other than `SYS_PRX_RESIDENT` makes Lv-2 unload the module.
- `module_start` runs on the thread that calls `sysPrxStartModule`.

The exports, in an `exports.S` next to the C sources:

```asm
#include <sys/prx_module.h>

PRX_LIBRARY_BEGIN(mymodule, "mymodule")
    PRX_EXPORT_FUNC(mymodule_add, 0x6d790001)
PRX_LIBRARY_END(mymodule)
```

Each export has a 32-bit NID that importers use to find it. Any value works as
long as it is unique within the library and never changes once programs use
it; the stub library is generated from the module, so both sides always
agree. A module can declare several libraries (repeat the
`PRX_LIBRARY_BEGIN`/`END` block); set `PRX_LIBRARY` to choose which one the
stub library is built for.

## What a module cannot do

- **No thread-local storage.** The loader has no TLS segment for modules, and
  `prxgen build` refuses a module with `.tdata`/`.tbss`. newlib keeps its
  per-thread state in TLS, so anything that reaches it (errno, `malloc`,
  stdio, `printf`) cannot be linked into a module. TLS-free C code and lv2
  system calls and imports (for example `sysGetSystemTime`, which the sample
  module uses) work.
- **No static constructors.** `__attribute__((constructor))` functions and
  C++ static objects are not run; `prxgen build` warns when a module has any.
  Do initialisation in `module_start`.
- **Function exports only**, no variable or TLS exports.
  `SYS_MODULE_EXIT` and `SYS_MODULE_STOP_LEVEL` fail to compile.
- **RSX-mapped memory** (`.rsx_*` sections) is not available; the link fails.

## Build rules

`ppu_rules` provides, for a project that includes it:

| Rule | Does |
|---|---|
| `$(OUTPUT).prx: $(OFILES)` | links `$(OUTPUT).prx.elf` with `lv2-prx-crt.o` and `-nostartfiles -Wl,-q -Wl,--no-toc-optimize -T lv2-prx.ld`, then `prxgen build` and `prxgen check` (the report is in `$(BUILDDIR)/<name>.prx.check`; a module that fails is deleted) |
| `$(OUTPUT).sprx: $(OUTPUT).prx` | `make_sprx` writes the signed `.sprx` |
| `lib<name>.a: <name>.prx` with recipe `$(prx_stub)` | generates `exports.h` and `config.h` from the module (`prxgen exports --config`) and builds the stub library with PSL1GHT's stub sources |

Variables:

| Variable | Meaning |
|---|---|
| `MODULE_NAME`, `MODULE_VERSION` (`major.minor`), `MODULE_ATTRIBUTES` | override `SYS_MODULE_INFO`; must agree with it when both are given |
| `PRX_LIBRARY` | the library to build the stub for, when the module exports several |
| `PRX_LDSCRIPT`, `PRX_CRT`, `PRX_STUB_SRC` | locations of `lv2-prx.ld`, `lv2-prx-crt.o` and the stub sources |

Without the rules, the same steps by hand:

```sh
ppu-gcc -O2 -mcpu=cell -I$PSL1GHT/ppu/include -c module.c exports.S
ppu-gcc module.o exports.o $PS3DEV/ppu/ppu/lib/lv2-prx-crt.o \
    -nostartfiles -Wl,-q -Wl,--no-toc-optimize -T $PS3DEV/ppu/ppu/lib/lv2-prx.ld -llv2 \
    -o mymodule.prx.elf
prxgen build mymodule.prx.elf -o mymodule.prx
prxgen check mymodule.prx
make_sprx mymodule.prx mymodule.sprx          # signed; do not use fself on a module
```

Run `prxgen build` on the unstripped link output: it needs the symbol table
and the relocations that `-Wl,-q` keeps. Do not run `sprxlinker` on a module.

## prxgen

```
prxgen build <input.elf> -o <output.prx> [--name <name>] [--version <major.minor>]
             [--attributes <n>] [--allow-unrelocated-module-info] [-q]
prxgen check <module.prx>
prxgen exports <module.prx> [-o <file>] [--library <name>] [--format h|yaml] [--config <config.h>]
```

- `build` writes the module header, finds the module-info block, converts the
  linker's relocations into the module's relocation segment, fills in every
  function descriptor's 32-bit `{code, toc}` word and relocates it, and fills
  in the import counts of the module's own imports.
- `check` validates a module against what the Lv-2 loader requires, and
  simulates loading it at two different addresses: every exported function and
  every function descriptor must resolve to code and to the module's TOC. Keep
  it in the build: the mistakes it finds produce modules that load without an
  error and then export nothing, or jump to address 0 on the first call.
- `exports` prints the export table as a stub library `exports.h` (default) or
  as YAML.

`make -C tools/prxgen check` runs prxgen's tests. It builds the test modules with the PPU
toolchain first, so it needs `PS3DEV` (and the toolchain installed there).

## Status

- Tested on a PS3 (firmware 4.84, HEN 3.0.3): a signed `.sprx` loaded from an
  installed package's program loads, runs `module_start`, serves calls into its
  exports (including its own imports, data writes, jump tables and function
  pointers), stops and unloads, in two separate runs. The raw `.prx` is refused
  (`0x80011148`). A fake-signed module shuts the console down (see above).
- The module layout follows what retail Lv-2 requires (separate code and data
  segments with the SPU permission bits, 28-byte export records); `prxgen check`
  enforces it.
- VSH plugins (modules loaded into the XMB by a plugin loader) have different
  start/stop rules and are not covered.

## Credits

The module format work, the linker script and crt layout, the export macros and
the tool `prxgen` is ported from come from
[PS3DK](https://github.com/FirebirdTA01/PS3DK) (MIT), adapted to PSL1GHT's
toolchain and function descriptors.
