# Building PRX modules

A PRX is a relocatable module that a running PS3 program loads with
`sysPrxLoadModule`, starts with `sysPrxStartModule` and then calls like a
library. The same kind of module, loaded into the XMB by HEN or a CFW, is a
VSH plugin. PSL1GHT builds both with the normal toolchain plus:

- `lv2-prx-crt.o`, `lv2-prx-libc.o` and `lv2-prx.ld` (installed next to
  `lv2.ld`): the module's runtime objects and linker script;
- `<sys/moduleexport.h>` and `<sys/prx_module.h>`: the module's identity, entry
  points and exports;
- `prxgen`: turns the linked ELF into a module, validates it, reads its export
  table back out, and computes NIDs;
- for VSH plugins, `libvsh` and `<vsh/vsh.h>`, `<vsh/plugin.h>`: the XMB's own
  C library, heap and functions.

Starting points:

- `templates/prx`: a module;
- `samples/sys/prxload`: a module (`module/`) and a program that loads and calls it;
- `templates/vsh-plugin`: a VSH plugin.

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
   | installed package (`EBOOT.BIN`) or `.self`, on a console | `.sprx` (tested on HEN 4.84 and CFW 4.93) |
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
   > from `make sprx` loads and runs on the same console, and on CFW 4.93. The
   > build rules do not produce a fake-signed module.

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
- `module_start` runs on the thread that calls `sysPrxStartModule` (for VSH
  plugins, see "The loader's thread" below).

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

### Constructors, destructors and newlib

- Static constructors (`__attribute__((constructor))`, C++ static objects,
  in priority order) run inside `sysPrxStartModule`, before `module_start`.
- Destructors (C++ static objects, `__attribute__((destructor))`, and
  handlers registered with `atexit`) run inside `sysPrxStopModule`, after
  `module_stop` returns `SYS_PRX_STOP_OK`. If `module_start` returns anything
  but `SYS_PRX_RESIDENT`, they run before Lv-2 unloads the module.
- newlib works: `malloc`, `printf` and the rest of stdio, `errno`, files,
  time. When a module uses it, the build links the module a second time with
  `lv2-prx-libc.o` and librt, which give the module's copy of newlib its
  system calls (`linking ... (with newlib support)` in the build output).
- The module's `malloc` uses a heap of its own, allocated on the first
  `malloc` and freed when the module stops. It is 256 KB by default; set
  another size with `SYS_MODULE_HEAP_SIZE(bytes)` at file scope (rounded up
  to 64 KB). A request the heap cannot satisfy returns NULL with `ENOMEM`.
- At stop the module's stdout/stderr are flushed and the locks newlib created
  are destroyed, so a module can be loaded and unloaded repeatedly.
- The module has one newlib state for all threads: `errno` and stdio buffers
  are shared by every thread that calls into the module.
- `exit()` from module code ends the whole process.
- A stopped module cannot be started again without unloading it: its heap is
  gone. Unload and load it again instead.

## What a module cannot do

- **No thread-local storage** (`__thread`, `thread_local`). The loader has no
  TLS segment for modules, and `prxgen build` refuses a module with
  `.tdata`/`.tbss`. newlib's own per-thread state is replaced by a per-module
  one (see above), so newlib itself is fine.
- **C++ exceptions and RTTI** have not been tested in modules; build C++
  modules with `-fno-exceptions -fno-rtti`.
- **Function exports only**, no variable or TLS exports.
  `SYS_MODULE_EXIT` and `SYS_MODULE_STOP_LEVEL` fail to compile.
- **RSX-mapped memory** (`.rsx_*` sections) is not available; the link fails.

## VSH plugins

A VSH plugin is a PRX module that HEN or a CFW plugin loader loads into the
XMB (VSH) process, at boot from the loader's list file or on request (for
example through PS3MAPI). `templates/vsh-plugin` is a starting point: it starts
a worker thread, shows an XMB notification 10 seconds later, and keeps the
thread running until the plugin is stopped.

### Building

- **Ship the signed `.sprx`** (`make` builds it). A fake-signed module shuts a
  HEN console down.
- **Padded.** HEN and Cobra refuse to load a plugin whose file is shorter than
  its SCE header's header size plus ELF size (a guard against truncated
  uploads), returning `0x80010002`. A signed module always is shorter (it has
  no section data and is compressed), so the template sets
  `SPRX_FLAGS := --pad`: `make_sprx --pad` appends zeros up to that size. The
  signature does not cover the tail, and the kernel loader ignores it.
- **No newlib.** A plugin uses the XMB's own C library and heap instead of
  bringing its own: the template links with `-nostdlib` and
  `-llv2 -lvsh -lgcc`. newlib's headers (`<string.h>`, `<stdio.h>`,
  `<stdlib.h>`, `<math.h>`, `<malloc.h>`) still give the prototypes; a
  function the XMB does not export (see `ppu/sprx/libvsh/stdc/stdc.nids`)
  fails to link instead of failing at run time.
  - Available: memory and string functions, `strtol`, `qsort`/`bsearch`,
    `rand`, `snprintf`/`sprintf`/`vsnprintf`/`sscanf`, `printf`/`puts` (to the
    TTY), common math, and `malloc`/`free`/`calloc`/`realloc`/`memalign` (the
    XMB's heap).
  - Variadic calls (`snprintf` and friends) may pass at most 12 arguments in
    all, and arguments after the 8th are passed as 32-bit values (no `double`
    or `long long` there).
  - Not available: `FILE` streams, `errno`, locale, wide characters. Use the
    `sysLv2Fs*` system calls (`<sys/file.h>`) for files.

### Running inside the XMB

- **The loader's thread.** Cobra/HEN run `module_start` and `module_stop` on a
  kernel thread with no TLS area, a 4 KiB stack and a poisoned return address:
  returning from it crashes the XMB. The PRX crt detects that thread and ends
  it with the thread-exit system call instead, and after `module_stop` it
  sends the "stopped" report that the loader leaves to the module, so
  unloading completes. Plugin code needs nothing for this, but `module_start`
  and `module_stop` must stay small (4 KiB of stack, no TLS): start a thread
  and return. The detection and the report follow PS3DK's notes.
- **Lifecycle** (`<vsh/plugin.h>`): `vshPluginThreadStart()` in
  `module_start`, `vshPluginShouldStop()` in the thread's loop,
  `vshPluginThreadStop()` in `module_stop`. A plugin that unloads itself is
  not covered yet.
- **XMB calls** (`<vsh/vsh.h>`): `vshNotify(text)` (an XMB notification),
  `vshmain_get_running_mode()` (XMB, game, video player or emulator),
  `vshmain_get_game_process_id()`, `paf_view_find(name)` (a loaded XMB
  plugin) and `paf_plugin_get_interface()`. They exist only inside the XMB.
- **Callbacks.** The XMB calls a function pointer through Sony's 8-byte
  `{code32, toc32}` descriptor, not PSL1GHT's 24-byte one; a plain PSL1GHT
  function pointer makes it jump to address 0 (on a console, `qsort` with a
  comparison function froze the XMB). libvsh's `qsort` and `bsearch` are
  wrappers that pass `__get_opd32(cmp)` (`<ppu-asm.h>`), as PSL1GHT's other
  callback wrappers do. Do the same for any other XMB function that takes a
  callback.

### Installing and testing

- **Try a new plugin with a loader app first.** A plugin in the loader's list
  file starts at every boot (on HEN, every time HEN is enabled), so one that
  crashes the XMB there can lock the console into a crash at every start.
  Loading it once instead, into a free plugin slot through PS3MAPI (Cobra and
  HEN's system call 8), means a restart clears any crash. Apps such as
  webMAN MOD can do this.
- **Then install it**: copy the `.sprx` to the console and add its path to the
  loader's list file (HEN and Cobra use different files; see their
  documentation), then restart.

### libvsh

`ppu/sprx/libvsh` is built from short per-library lists (`<lib>/<lib>.nids`):
`stdc` (the XMB's C library, 53 functions), `allocator` (its heap), `paf`,
`vshmain`, `vshtask` and `vshcommon`.

- NIDs of named functions are computed from the names (`prxgen nid`),
  including C++ names such as `paf::View::Find`. The XMB functions whose
  export names are unknown (the notifications and the game process id) carry
  explicit NIDs, each with a comment citing its source.
- A notification with an icon other than the default one: look the texture
  up with `paf_view_get_texture` (for example system_plugin's
  `tex_notification_caution`, or `tex_notification_trophy_gold`), then call
  `vshNotifyIcon(texture, utf16_text)`.  Its export takes 12 arguments, so
  its stub is the `va` kind that copies the stack arguments.
- Every NID was cross-checked against RPCS3's XMB (firmware 4.92), which
  exports all of them, and against the names in PS3GhidraScripts' `nids.txt`
  (as included in [Cell-Headers](https://github.com/Fancy2209/Cell-Headers)).
- To add a function, add its name (or `name 0xNID` with a source) to the list,
  run `make -C ppu/sprx/libvsh regen`, and commit the regenerated `exports.h`
  (`make -C ppu/sprx/libvsh check`, which CI runs, fails if they differ).

## Build rules

`ppu_rules` provides, for a project that includes it:

| Rule | Does |
|---|---|
| `$(OUTPUT).prx: $(OFILES)` | links `$(OUTPUT).prx.elf` with `lv2-prx-crt.o` and `-nostartfiles -Wl,-q -Wl,--no-toc-optimize -T lv2-prx.ld`; if the module uses newlib, links it again adding `lv2-prx-libc.o -lrt`; then `prxgen build` and `prxgen check` (the report is in `$(BUILDDIR)/<name>.prx.check`; a module that fails is deleted) |
| `$(OUTPUT).sprx: $(OUTPUT).prx` | `make_sprx` writes the signed `.sprx`, with `$(SPRX_FLAGS)` |
| `lib<name>.a: <name>.prx` with recipe `$(prx_stub)` | generates `exports.h` and `config.h` from the module (`prxgen exports --config`) and builds the stub library with PSL1GHT's stub sources |

Variables:

| Variable | Meaning |
|---|---|
| `MODULE_NAME`, `MODULE_VERSION` (`major.minor`), `MODULE_ATTRIBUTES` | override `SYS_MODULE_INFO`; must agree with it when both are given |
| `PRX_LIBRARY` | the library to build the stub for, when the module exports several |
| `SPRX_FLAGS` | options for `make_sprx`: `--pad` for VSH plugins, `--game` for a module that goes into a game's process |
| `PRX_LDSCRIPT`, `PRX_CRT`, `PRX_LIBC`, `PRX_STUB_SRC` | locations of `lv2-prx.ld`, `lv2-prx-crt.o`, `lv2-prx-libc.o` and the stub sources |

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

- A module that uses newlib also needs `$PS3DEV/ppu/ppu/lib/lv2-prx-libc.o` and
  `-lrt` (after the module's objects, before `-llv2`); `prxgen build` refuses
  it without them.
- A VSH plugin links with `-nostdlib ... -llv2 -lvsh -lgcc` instead, and is
  signed with `make_sprx --pad`.
- A module that goes into a game's process is signed with
  `make_sprx --game` (see "Signing" below).
- Run `prxgen build` on the unstripped link output: it needs the symbol table
  and the relocations that `-Wl,-q` keeps. Do not run `sprxlinker` on a module.

## Signing

`make_sprx` signs a module as a VSH module by default: the XMB's auth ID
(`0x1070000052000001`) and VSH capabilities.  That is what a VSH plugin
needs, and a homebrew application's own modules (loaded with
`sysPrxLoadModule`, like the prxload sample's) load with it too.

`make_sprx --game` signs it like `make_self` signs a game: the game auth ID
(`0x1010000001000003`), application capabilities, and the section table.
Use it for a module that goes into a game's process, such as one a VSH
plugin loads into the running game with PS3MAPI
(`ps3mapi_load_process_modules`).  On PS3HEN 4.84 a VSH-signed module there
makes the load hang instead of failing: the call never returns, and the XMB
then stays on its busy clock until a reboot.  Signed with `--game`, the same
module loads, even with the in-game XMB open.  Sony-SDK modules made for
games have the same auth ID.

`--game` and `--pad` can be combined; the order doesn't matter.

## prxgen

```
prxgen build <input.elf> -o <output.prx> [--name <name>] [--version <major.minor>]
             [--attributes <n>] [--allow-unrelocated-module-info] [-q]
prxgen check <module.prx>
prxgen exports <module.prx> [-o <file>] [--library <name>] [--format h|yaml] [--config <config.h>]
prxgen nid <name>...
prxgen nids <list.nids> [-o <exports.h>]
```

- `build` writes the module header, finds the module-info block, converts the
  linker's relocations into the module's relocation segment, fills in every
  function descriptor's 32-bit `{code, toc}` word and relocates it, and fills
  in the import counts of the module's own imports. It refuses a module with
  thread-local storage, and one that uses newlib without `lv2-prx-libc.o`.
- `check` validates a module against what the Lv-2 loader requires, and
  simulates loading it at two different addresses: every exported function and
  every function descriptor must resolve to code and to the module's TOC. Keep
  it in the build: the mistakes it finds produce modules that load without an
  error and then export nothing, or jump to address 0 on the first call.
- `exports` prints the export table as a stub library `exports.h` (default) or
  as YAML.
- `nid` prints the NID of each function name: the first four bytes of
  SHA-1(name + a fixed suffix), little-endian, as Lv-2 libraries use.
- `nids` turns a list into a stub library `exports.h`: `name` (NID computed),
  `name 0xNID` (explicit), `alias = RealName` (NID of `RealName`), and
  `va <n>` after either for variadic functions (at most 12).

`make -C tools/prxgen check` runs prxgen's tests. It builds the test modules
with the PPU toolchain first, so it needs `PS3DEV` (and the toolchain
installed there).

## Status

Tested on PS3 consoles:

- **Modules** (firmware 4.84 with HEN 3.0.3, and CFW 4.93): a signed `.sprx`
  loaded from an installed package's program loads, runs `module_start`,
  serves calls into its exports (including its own imports, data writes, jump
  tables and function pointers), stops and unloads. The raw `.prx` is refused
  (`0x80011148`); a fake-signed module shuts a HEN console down.
- **Constructors, destructors and newlib in modules** (firmware 4.84, HEN): a
  C++ module ran its static constructors in priority order, then `errno`,
  `malloc`/`free` (about 500 KB in a 1 MB module heap, `ENOMEM` past it) and
  `snprintf`; at stop its C++ destructors, C destructor and `atexit` handler
  ran. It loaded and stopped 20 times in a row.
- **VSH plugins** (firmware 4.84, HEN): a test plugin loaded into the XMB
  through HEN's plugin slots started, ran 17 of 17 checks (the XMB's C library
  including `qsort` with a callback, its heap, the running mode, finding
  `system_plugin`) and showed its XMB notification, alongside webMAN MOD.
  Unloaded through PS3MAPI, it ran `module_stop`, its worker thread finished
  and the unload call returned 0.

The module layout follows what retail Lv-2 requires (separate code and data
segments with the SPU permission bits, 28-byte export records); `prxgen check`
enforces it.

## Credits

- The module format work, the linker script and crt layout, the export macros,
  the tool `prxgen` is ported from, and the notes on the VSH plugin loader's
  thread come from [PS3DK](https://github.com/FirebirdTA01/PS3DK) (MIT),
  adapted to PSL1GHT's toolchain and function descriptors.
- libvsh's explicit NIDs and the XMB function signatures:
  [ArtemisPS3](https://github.com/Dnawrkshp/ArtemisPS3) (MIT) and psdevwiki's
  [VSH Exports](https://www.psdevwiki.com/ps3/VSH_Exports) page; Sony names
  for two of them from PS3GhidraScripts' `nids.txt` (via
  [Cell-Headers](https://github.com/Fancy2209/Cell-Headers)).
- The PRX design discussion in
  [PSL1GHT issue #67](https://github.com/ps3dev/PSL1GHT/issues/67).
