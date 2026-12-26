# librsxcgc: the rsx-cgc shader compiler

rsx-cgc compiles Cg vertex and fragment programs for the RSX (profiles `rsx_vp` and `rsx_fp`) into
the rsxShaderProgram container (`common/rsx_shader_program.h`). It is built twice from the
sources in `common/`:

- `tools/rsx-cgc`: the command line compiler for the host, which `ppu_rules` runs for `.vcg` and
  `.fcg` files.
- `ppu/`: `librsxcgc.a`, the same compiler for the PPU, to compile shaders at run time
  (`#include <rsx/rsxcgc.h>`, link with `-lrsxcgc`). Calls from several threads wait for each
  other (`ppu/rsxcgc_ppu.c`): the compiler compiles one program at a time.

## Optimization levels: `-O1`, `-O2`, `-O3`

As with gcc, a higher level optimizes more and takes longer to compile: the fragment programs it
gives take fewer cycles.

| | Default of | Cycles, against `-O1` | Compile time, against `-O1` |
|---|---|---|---|
| `-O1` | the library | | 0.2 to 0.7 s for a typical lighting shader on the PS3 |
| `-O2` | | 1.5% fewer on average | about twice |
| `-O3` | the command line | 4% fewer on average | about twelve times |

The averages are over 506 test programs; larger lighting shaders gain more (43 of them: 2.5% with
`-O2`, 5% with `-O3`). All levels compute the same, and vertex programs are the same with each. To
have the library optimize as far as the command line:

```c
const char *args[] = { "-profile", "rsx_fp", "-O3" };
rsxCgcResult res;

if(rsxCgcCompile("shader.fcg", source, args, 3, &res) == 0) {
	/* res.program, res.size: the rsxShaderProgram container */
}
rsxCgcFreeResult(&res);
```

On the host, `rsx-cgc -O1` gives the program the library gives by default; with the build rules,
add it to `CGCFLAGS`. `rsx-cgc -help` lists the other options.

## Where the sources come from

`common/` is a copy of the compiler's sources from <https://github.com/shagkur/cgcomp-v2>, commit
`3e8b749`. Develop there and copy the result here; don't change the copies. Not copied: the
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
