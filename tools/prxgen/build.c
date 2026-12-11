/*
 * build.c - `prxgen build': turn a -Wl,-q linked Lv-2 ELF into a PRX module.
 *
 * What a linker cannot do for us:
 *   1. stamp EI_OSABI = 0x66, e_type = 0xFFA4, e_entry = 0;
 *   2. write the module info block's file offset into PHDR[0].p_paddr, the
 *      only way the loader finds that block;
 *   3. convert the retained ELF relocations into the 0x700000A4 relocation
 *      segment (and, for PSL1GHT, fill and relocate the compact words of
 *      every function descriptor).
 *
 * Every original byte keeps its file offset: the relocation blob is appended
 * and the reserved 0x700000A4 program header from lv2-prx.ld is filled in
 * place, so e_phoff stays inside PHDR[0] (a signed .sprx keeps only what the
 * segments cover).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "prxgen.h"

static size_t align_up(size_t v, size_t a) { return (v + a - 1) & ~(a - 1); }

static void write_phdr(uint8_t *b, const Phdr *p)
{
	wr32(b, p->p_type);
	wr32(b + 4, p->p_flags);
	wr64(b + 8, p->p_offset);
	wr64(b + 16, p->p_vaddr);
	wr64(b + 24, p->p_paddr);
	wr64(b + 32, p->p_filesz);
	wr64(b + 40, p->p_memsz);
	wr64(b + 48, p->p_align);
}

static uint64_t section_size(const Elf *elf, const char *name)
{
	const Shdr *s = elf_section(elf, name);
	return (s && (s->sh_flags & SHF_ALLOC)) ? s->sh_size : 0;
}

int cmd_build(const BuildOptions *o)
{
	size_t size, i, out_size, reloc_off, blob_size, phnum, seg;
	uint8_t *data, *out;
	Elf elf;
	ModuleInfoLoc loc;
	Identity declared, id;
	int have_declared, patched_imports, mi_relocs = 0, version[2], reserved = -1;
	const Phdr *seg0;
	uint64_t p_paddr, phoff;
	Conversion conv;
	Phdr *phdrs;
	const char *base;

	data = read_file(o->input, &size);
	elf_parse(&elf, data, size, o->input);

	if (elf.e_type != ET_EXEC) {
		if (elf.e_type == ET_SCE_PPURELEXEC)
			die("%s is already a PRX (e_type = 0xFFA4); run prxgen on the linker output, not on its "
			    "own result", o->input);
		die("expected a linked executable (e_type = 2), found e_type = %u", elf.e_type);
	}
	if (elf.e_phnum == 0) die("no program headers");
	if (elf.phdrs[0].p_type != PT_LOAD)
		die("program header 0 is type 0x%x, not PT_LOAD.\nThe loader reads the module info through "
		    "PHDR[0].p_paddr, so the first program header must be the first loadable segment.",
		    elf.phdrs[0].p_type);
	for (i = 0; i < elf.nloads; i++)
		if ((elf.loads[i].p_flags & PF_W) && (elf.loads[i].p_flags & PF_X))
			die("PT_LOAD segment %zu (vaddr 0x%llx, flags 0x%x) is both writable and executable.\n"
			    "Retail Lv-2 freezes a module that writes its own .data/.bss when they share an "
			    "executable segment. Link with lv2-prx.ld, which puts code in an RX segment and the "
			    "TOC, .opd and data in a separate RW segment.", i,
			    (unsigned long long)elf.loads[i].p_vaddr, elf.loads[i].p_flags);

	/* A module has no TLS: the loader accepts no PT_TLS segment. */
	if (section_size(&elf, ".tdata") || section_size(&elf, ".tbss"))
		die("the module uses thread-local storage (.tdata/.tbss is not empty), which a PRX cannot "
		    "have. Look for __thread / thread_local variables in the module or a library it links. "
		    "(newlib's own TLS, __getreent, is replaced by lv2-prx-crt.o; if it is still pulled in, "
		    "the module was not linked with lv2-prx-crt.o.)");

	/* newlib reaches the system through its __syscalls table, which only
	   lv2-prx-libc.o fills in for a module: without it the first malloc, printf
	   or lock calls address 0. */
	{
		const Sym *sc = elf_symbol(&elf, "__syscalls");
		const Sym *fini = elf_symbol(&elf, "__psl1ght_prx_libc_fini");

		if (sc && sc->st_shndx != 0 && (!fini || fini->st_bind != 1))
			die("the module uses newlib (it contains newlib's __syscalls table) but was not linked "
			    "with lv2-prx-libc.o, which fills that table in: its first malloc, printf, file or "
			    "lock call would jump to address 0. Link lv2-prx-libc.o and -lrt after the module's "
			    "objects (ppu_rules does this automatically).");
	}

	loc = locate_module_info(&elf);
	seg0 = &elf.phdrs[0];
	if (!phdr_contains(seg0, loc.vaddr))
		die("the module info block at 0x%llx is not inside the first PT_LOAD segment (0x%llx..0x%llx)",
		    (unsigned long long)loc.vaddr, (unsigned long long)seg0->p_vaddr,
		    (unsigned long long)(seg0->p_vaddr + seg0->p_memsz));
	p_paddr = seg0->p_offset + (loc.vaddr - seg0->p_vaddr);
	if (p_paddr == 0)
		die("computed PHDR[0].p_paddr is 0, which the loader reads as 'no module info present'; move "
		    "the module info block off the very start of the segment");

	have_declared = read_identity(&elf, &declared);
	version[0] = o->version_major;
	version[1] = o->version_minor;
	resolve_identity(have_declared ? &declared : NULL, o->name, o->have_version ? version : NULL,
			 o->have_attributes ? &o->attributes : NULL, &id);

	/* Leave room to append the relocation blob later. */
	out = xmalloc(size);
	memcpy(out, data, size);
	write_identity(out, size, &loc, &id);
	patched_imports = fixup_import_counts(&elf, out);
	convert_relocs(&elf, out, &conv, o->test_skip_descriptors);

	/* The module info pointer fields are read after relocation, so all five
	   (toc, exports_start/end, imports_start/end) must be relocated. */
	for (i = 0; i < conv.relocs.n; i++) {
		const PrxReloc *r = &conv.relocs.v[i];
		uint64_t addr = elf.loads[r->index_addr].p_vaddr + r->offset;
		if (addr >= loc.vaddr && addr < loc.vaddr + MODULE_INFO_SIZE) mi_relocs++;
	}
	if (mi_relocs < 5) {
		char msg[600];
		snprintf(msg, sizeof(msg), "only %d of the module info block's 5 pointer fields (toc, "
			 "exports_start, exports_end, imports_start, imports_end) carry relocations.\nThe loader "
			 "applies relocations before reading that block, so an unrelocated field is read as a "
			 "link-time address and the module walks garbage.", mi_relocs);
		if (!o->allow_unrelocated_module_info)
			die("%s\nPass --allow-unrelocated-module-info to build anyway.", msg);
		warnx("%s", msg);
	}
	for (i = 0; i < conv.nwarnings; i++) warnx("%s", conv.warnings[i]);

	/* Append the relocation segment. */
	blob_size = conv.relocs.n * PRX_RELOC_SIZE;
	reloc_off = align_up(size, 16);
	out_size = reloc_off + blob_size;
	out = xrealloc(out, out_size);
	memset(out + size, 0, out_size - size);
	for (i = 0; i < conv.relocs.n; i++)
		reloc_write(&conv.relocs.v[i], out + reloc_off + i * PRX_RELOC_SIZE);

	/* Rebuild the program header table. */
	phnum = elf.e_phnum;
	phdrs = xmalloc(sizeof(Phdr) * (phnum + 1));
	memcpy(phdrs, elf.phdrs, sizeof(Phdr) * phnum);
	phdrs[0].p_paddr = p_paddr;
	for (i = 0, seg = 0; i < phnum; i++) {
		if (phdrs[i].p_type != PT_LOAD) continue;
		/* Retail Lv-2 refuses a segment without the SPU read bit (0x80010007);
		   shipped data segments are SPU-writable too. */
		phdrs[i].p_flags |= PF_SPU_R;
		if (phdrs[i].p_flags & PF_W) phdrs[i].p_flags |= PF_SPU_W;
		/* p_paddr means "module info offset" only on PHDR[0]. */
		if (seg++ > 0) phdrs[i].p_paddr = 0;
	}
	for (i = 0; i < phnum; i++)
		if (phdrs[i].p_type == PT_SCE_PPURELA && phdrs[i].p_filesz == 0) reserved = (int)i;
	if (reserved < 0) {
		reserved = (int)phnum++;
		warnx("no reserved 0x700000A4 program header (link with lv2-prx.ld): appending the program "
		      "header table; the unsigned .prx loads, but a signed .sprx will not");
	}
	memset(&phdrs[reserved], 0, sizeof(Phdr));
	phdrs[reserved].p_type = PT_SCE_PPURELA;
	phdrs[reserved].p_offset = reloc_off;
	phdrs[reserved].p_filesz = blob_size;
	phdrs[reserved].p_align = 4;

	if (phnum == elf.e_phnum) {
		phoff = elf.e_phoff;
		if (phoff + phnum * PHDR_SIZE > out_size) die("reserved program header table runs past the image");
	} else {
		phoff = align_up(out_size, 8);
		out = xrealloc(out, phoff + phnum * PHDR_SIZE);
		memset(out + out_size, 0, phoff + phnum * PHDR_SIZE - out_size);
		out_size = phoff + phnum * PHDR_SIZE;
	}
	for (i = 0; i < phnum; i++) write_phdr(out + phoff + i * PHDR_SIZE, &phdrs[i]);

	/* ELF header. */
	out[7] = ELFOSABI_LV2;
	wr16(out + 16, ET_SCE_PPURELEXEC);
	wr64(out + 24, 0);
	wr64(out + 32, phoff);
	wr16(out + 56, (uint16_t)phnum);

	write_file(o->output, out, out_size);

	if (!o->quiet) {
		base = strrchr(o->input, '/');
		printf("prxgen: %s -> %s\n", base ? base + 1 : o->input, o->output);
		printf("  module         %s v%u.%u attributes 0x%04x\n", id.name, id.major, id.minor, id.attributes);
		printf("  module info    vaddr 0x%llx, file offset 0x%llx -> PHDR[0].p_paddr 0x%llx\n",
		       (unsigned long long)loc.vaddr, (unsigned long long)loc.file_offset, (unsigned long long)p_paddr);
		printf("  relocations    %zu emitted, %zu dropped as load-invariant (%zu bytes)\n",
		       conv.relocs.n, conv.dropped, blob_size);
		printf("  descriptors    %zu .opd entries filled and relocated, %zu TOC words bound to .TOC.\n",
		       conv.opd_entries, conv.toc_fixed);
		printf("  module info    %d relocated pointer fields\n", mi_relocs);
		for (i = 0, seg = 0; i < phnum; i++)
			if (phdrs[i].p_type == PT_LOAD)
				printf("  segment %zu      vaddr 0x%llx memsz 0x%llx flags 0x%08x\n", seg++,
				       (unsigned long long)phdrs[i].p_vaddr, (unsigned long long)phdrs[i].p_memsz,
				       phdrs[i].p_flags);
		if (patched_imports > 0)
			printf("  .lib.stub      %d import record(s) had num_func filled in\n", patched_imports);
	}

	free(phdrs);
	free(out);
	free(conv.relocs.v);
	for (i = 0; i < conv.nwarnings; i++) free(conv.warnings[i]);
	free(conv.warnings);
	elf_free(&elf);
	free(data);
	return 0;
}
