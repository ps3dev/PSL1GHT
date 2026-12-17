# librsxcgc: the rsx-cgc shader compiler

rsx-cgc compiles Cg vertex and fragment programs for the RSX (profiles `rsx_vp` and `rsx_fp`) into
the rsxShaderProgram container (`common/rsx_shader_program.h`). It is built twice from the
sources in `common/`:

- `tools/rsx-cgc`: the command line compiler for the host, which `ppu_rules` runs for `.vcg` and
  `.fcg` files.
- `ppu/`: `librsxcgc.a`, the same compiler for the PPU, to compile shaders at run time
  (`#include <rsx/rsxcgc.h>`, link with `-lrsxcgc`). Calls from several threads wait for each
  other (`ppu/rsxcgc_ppu.c`): the compiler compiles one program at a time.

## Where the sources come from

`common/` is a copy of the compiler's sources from <https://github.com/shagkur/cgcomp-v2>, commit
`c095c90`. Develop there and copy the result here; don't change the copies. Not copied: the
tests, the encoder test tool `rsxvpasm.c`, the sample shaders and the build files.

Two of the files are generated and copied as they are, so that no build here needs bison or a
host program: `parser.c` and `parser.h` (bison, from `parser.y`) and `stdlib.c` (the compiler's
built-in standard library, made from `stdlib.cg` by `tokenize.c`).

To update: in cgcomp-v2, `make` (it regenerates `stdlib.c`, and `parser.c` when `parser.y`
changed) and `make check`; then copy every `.c` and `.h` file except `rsxvpasm.c`, plus
`parser.y`, `stdlib.cg`, `LICENSE` and `LICENSING.md`, and name the new commit above.
`common/rsx_shader_program.h` is also the container layout librsx reads: librsx's build takes it
from here, and `make install` in PSL1GHT's `ppu` folder installs it next to `rsx/rsx_program.h`.

## License

Not PSL1GHT's MIT license: the compiler is based on NVIDIA's open source Cg compiler. The files
taken from it stay under NVIDIA's license; the RSX parts are under the Apache License 2.0
(`LICENSE`). `LICENSING.md` says which file is under which. `ppu/rsxcgc_ppu.c` and the Makefiles
are part of PSL1GHT.
