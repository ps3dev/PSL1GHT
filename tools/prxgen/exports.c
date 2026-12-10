/*
 * exports.c - `prxgen exports': read a built module's export table back out.
 *
 * Default output is a PSL1GHT stub-library exports.h (EXPORT(name, nid);
 * lines), so the importer's stub archive can be built from the module itself
 * with the ppu/sprx/common sources.  --format yaml writes nidgen's library
 * YAML instead (library, module, exports: [{name, nid}]).
 *
 * Names come from .symtab: an export address is descriptor + 16, and the
 * function symbol's value is the descriptor.  A stripped module still yields
 * the NIDs; unnamed exports are written as nid_<hex>.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "prxgen.h"

static const char *export_name(const Elf *elf, uint32_t addr)
{
	size_t i;
	for (i = 0; i < elf->nsyms; i++)
		if (elf->syms[i].name[0] && elf->syms[i].st_value == (uint64_t)addr - OPD_COMPACT_OFF &&
		    elf->syms[i].st_shndx != SHN_UNDEF && elf->syms[i].name[0] != '.')
			return elf->syms[i].name;
	for (i = 0; i < elf->nsyms; i++)
		if (elf->syms[i].name[0] && elf->syms[i].st_value == addr && elf->syms[i].name[0] != '.')
			return elf->syms[i].name;
	return NULL;
}

static int plain_identifier(const char *s)
{
	if (!*s || isdigit((unsigned char)*s)) return 0;
	for (; *s; s++)
		if (!isalnum((unsigned char)*s) && *s != '_') return 0;
	return 1;
}

int cmd_exports(const char *input, const char *output, const char *library, int yaml, const char *config)
{
	size_t size, nrecs, i, nlibs = 0, unnamed = 0;
	uint8_t *data = read_file(input, &size);
	Elf elf;
	const Phdr *seg0;
	int64_t mi;
	LibRecord *recs, *chosen = NULL;
	FILE *f = stdout;
	char names[1024] = "";

	elf_parse(&elf, data, size, input);
	if (elf.e_type != ET_SCE_PPURELEXEC)
		die("%s is not a PRX (e_type = 0x%x, want 0xFFA4); run this on the module, not on the linker output",
		    input, elf.e_type);
	if (elf.nloads == 0 || elf.phdrs[0].p_type != PT_LOAD) die("program header 0 is not PT_LOAD");
	seg0 = &elf.phdrs[0];
	if (seg0->p_paddr == 0) die("PHDR[0].p_paddr is 0: this module carries no module info");
	mi = mem_offset_of_vaddr(&elf, seg0->p_vaddr + (seg0->p_paddr - seg0->p_offset));
	if (mi < 0 || (uint64_t)mi + MODULE_INFO_SIZE > size)
		die("the module info address implied by p_paddr is not inside any segment");
	if (rd32(data + mi + MI_EXPORTS_END) <= rd32(data + mi + MI_EXPORTS_START))
		die("module exports nothing");

	nrecs = walk_records(&elf, rd32(data + mi + MI_EXPORTS_START), rd32(data + mi + MI_EXPORTS_END), &recs);
	for (i = 0; i < nrecs; i++) {
		const char *n;
		if (!(recs[i].attributes & LIB_ATTR_LIBRARY)) continue; /* management record */
		n = record_name(&elf, recs[i].name_ptr);
		if (!*n) die("export record at 0x%llx sets the library bit but has no name", (unsigned long long)recs[i].vaddr);
		nlibs++;
		if (strlen(names) + strlen(n) + 3 < sizeof(names)) {
			if (names[0]) strcat(names, ", ");
			strcat(names, n);
		}
		if (library ? !strcmp(n, library) : !chosen) chosen = &recs[i];
	}
	if (nlibs == 0) die("module has export records but none is a named library");
	if (library && !chosen) die("module exports no library named '%s' (found: %s)", library, names);
	if (!library && nlibs > 1) die("module exports %zu libraries (%s); pass --library to choose one", nlibs, names);
	if (chosen->num_var || chosen->num_tlsvar)
		die("library '%s' exports %u variable(s) and %u TLS variable(s); only functions are supported",
		    record_name(&elf, chosen->name_ptr), chosen->num_var, chosen->num_tlsvar);

	if (output && !(f = fopen(output, "w"))) die("cannot create %s", output);
	{
		const char *lib = record_name(&elf, chosen->name_ptr);
		if (yaml) {
			if (!plain_identifier(lib)) die("library name '%s' needs YAML quoting this emitter does not do", lib);
			fprintf(f, "library: %s\nversion: 1\nmodule: %s\nexports:\n", lib, lib);
		} else {
			fprintf(f, "/* Exports of library \"%s\", read from %s by prxgen.\n"
				   "   Use with ppu/sprx/common to build the importer's stub library:\n"
				   "   config.h: #define LIBRARY_NAME \"%s\" ... */\n"
				   "#ifndef __EXPORTS_H__\n#define __EXPORTS_H__\n\n", lib, input, lib);
		}
		for (i = 0; i < chosen->num_func; i++) {
			int ok1 = 0, ok2 = 0;
			int64_t no = mem_offset_of_vaddr(&elf, (uint64_t)chosen->nids_ptr + i * 4);
			int64_t ao = mem_offset_of_vaddr(&elf, (uint64_t)chosen->addrs_ptr + i * 4);
			uint32_t nid = 0, addr = 0;
			const char *name;
			char placeholder[32];
			if (no >= 0 && (uint64_t)no + 4 <= size) { nid = rd32(data + no); ok1 = 1; }
			if (ao >= 0 && (uint64_t)ao + 4 <= size) { addr = rd32(data + ao); ok2 = 1; }
			if (!ok1 || !ok2) die("NID/address table entry %zu is outside the image", i);
			name = export_name(&elf, addr);
			if (!name) {
				snprintf(placeholder, sizeof(placeholder), "nid_%08x", nid);
				name = placeholder;
				unnamed++;
			}
			if (yaml) {
				if (!plain_identifier(name)) die("export name '%s' needs YAML quoting this emitter does not do", name);
				fprintf(f, "  - name: %s\n    nid: '0x%08x'\n", name, nid);
			} else {
				fprintf(f, "EXPORT(%s, 0x%08x);\n", name, nid);
			}
		}
		if (!yaml) fprintf(f, "\n#endif\n");
	}
	if (output) fclose(f);

	/* config.h for ppu/sprx/common: the import record's library name, and a
	   symbol for its FNID table that cannot collide with an exported name. */
	if (config) {
		const char *lib = record_name(&elf, chosen->name_ptr);
		const char *c;
		FILE *cf = fopen(config, "w");
		if (!cf) die("cannot create %s", config);
		fprintf(cf, "/* Stub library configuration for \"%s\", written by prxgen. */\n"
			    "#define LIBRARY_NAME\t\t\"%s\"\n#define LIBRARY_SYMBOL\t\t__prx_fnids_", lib, lib);
		for (c = lib; *c; c++) fputc(isalnum((unsigned char)*c) ? *c : '_', cf);
		fprintf(cf, "\n\n#define LIBRARY_HEADER_1\t0x2c000001\n#define LIBRARY_HEADER_2\t0x0009\n");
		if (fclose(cf) != 0) die("cannot write %s", config);
	}
	if (unnamed)
		warnx("%zu of %u exports had no symbol-table entry and are written as nid_<hex>; run on an unstripped "
		      "module to recover the real names", unnamed, chosen->num_func);

	free(recs);
	elf_free(&elf);
	free(data);
	return 0;
}
