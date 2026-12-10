/*
 * check.c - `prxgen check': validate a built PRX against what the Lv-2 loader
 * insists on, so a bad module is diagnosed here rather than as a silent
 * nothing-happened (or a jump to address 0) at load time.
 *
 * Beyond the structural checks, it simulates loading: the relocation segment
 * is applied with each PT_LOAD placed at independent bases (two layouts, code
 * below data and data below code), and every exported function and every
 * function descriptor must then resolve to code in an executable segment and
 * to the module's TOC.  That is what catches unfilled or unrelocated
 * descriptor words, which otherwise load cleanly and crash on first call.
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "prxgen.h"

static const uint32_t accepted_types[] = { 1, 4, 5, 6, 10, 11, 38, 44, 57 };

static int nerrors, nwarnings;
static char **messages;
static size_t nmessages;

static void add_msg(const char *kind, const char *fmt, va_list ap)
{
	char buf[1024];
	size_t n = (size_t)snprintf(buf, sizeof(buf), "  %s", kind);
	vsnprintf(buf + n, sizeof(buf) - n, fmt, ap);
	messages = xrealloc(messages, sizeof(char *) * (nmessages + 1));
	messages[nmessages] = xmalloc(strlen(buf) + 1);
	strcpy(messages[nmessages++], buf);
}

static void err(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void err(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	add_msg("ERROR:   ", fmt, ap);
	va_end(ap);
	nerrors++;
}

static void warn(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void warn(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	add_msg("warning: ", fmt, ap);
	va_end(ap);
	nwarnings++;
}

static int finish(void)
{
	size_t i;
	/* warnings first, then errors, as prx-gen prints them */
	for (i = 0; i < nmessages; i++)
		if (!strncmp(messages[i], "  warning", 9)) puts(messages[i]);
	for (i = 0; i < nmessages; i++)
		if (strncmp(messages[i], "  warning", 9)) puts(messages[i]);
	if (nerrors == 0) {
		puts("  OK");
		return 1;
	}
	printf("  %d error(s)\n", nerrors);
	return 0;
}

static int type_accepted(uint32_t t)
{
	size_t i;
	for (i = 0; i < sizeof(accepted_types) / sizeof(accepted_types[0]); i++)
		if (accepted_types[i] == t) return 1;
	return 0;
}

static uint32_t mem32(const Elf *elf, uint64_t vaddr, int *ok)
{
	int64_t off = mem_offset_of_vaddr(elf, vaddr);
	if (off < 0 || (uint64_t)off + 4 > elf->size) {
		*ok = 0;
		return 0;
	}
	*ok = 1;
	return rd32(elf->data + off);
}

/* ---- load simulation ---------------------------------------------------- */

typedef struct {
	const Elf *elf;
	uint64_t *base;
	uint8_t **mem;
	uint64_t *len;
} Image;

static int img_seg(const Image *im, uint64_t ea, uint64_t width)
{
	size_t i;
	for (i = 0; i < im->elf->nloads; i++)
		if (ea >= im->base[i] && ea - im->base[i] + width <= im->elf->loads[i].p_memsz) return (int)i;
	return -1;
}

static int img_rd32(const Image *im, uint64_t ea, uint32_t *v)
{
	int s = img_seg(im, ea, 4);
	if (s < 0) return 0;
	*v = rd32(im->mem[s] + (ea - im->base[s]));
	return 1;
}

static int img_rd64(const Image *im, uint64_t ea, uint64_t *v)
{
	int s = img_seg(im, ea, 8);
	if (s < 0) return 0;
	*v = rd64(im->mem[s] + (ea - im->base[s]));
	return 1;
}

static int img_is_code(const Image *im, uint64_t ea)
{
	int s = img_seg(im, ea, 4);
	return s >= 0 && (im->elf->loads[s].p_flags & PF_X) && (ea & 3) == 0;
}

/* Load one layout and apply the relocation segment as the loader does.
   Returns 0 (and reports) on a relocation it could not apply. */
static int img_load(Image *im, const Elf *elf, const uint64_t *base, const Phdr *rela, const char *layout)
{
	size_t i;
	im->elf = elf;
	im->base = xmalloc(sizeof(uint64_t) * elf->nloads);
	im->mem = xmalloc(sizeof(uint8_t *) * elf->nloads);
	im->len = xmalloc(sizeof(uint64_t) * elf->nloads);
	for (i = 0; i < elf->nloads; i++) {
		const Phdr *p = &elf->loads[i];
		im->base[i] = base[i];
		im->len[i] = ((p->p_memsz + 0xFF) & ~(uint64_t)0xFF) + 8;
		im->mem[i] = xmalloc(im->len[i]);
		if (p->p_offset <= elf->size && p->p_filesz <= elf->size - p->p_offset)
			memcpy(im->mem[i], elf->data + p->p_offset, p->p_filesz);
	}
	for (i = 0; rela && i < rela->p_filesz / PRX_RELOC_SIZE; i++) {
		PrxReloc r;
		uint8_t *at;
		uint64_t value, site;
		reloc_read(elf->data + rela->p_offset + i * PRX_RELOC_SIZE, &r);
		if (r.index_addr >= elf->nloads || (r.index_value != INDEX_VALUE_ABSOLUTE && r.index_value >= elf->nloads))
			return 0; /* reported by the structural checks */
		if (r.offset + 8 > im->len[r.index_addr]) return 0;
		at = im->mem[r.index_addr] + r.offset;
		site = im->base[r.index_addr] + r.offset;
		value = r.ptr + (r.index_value == INDEX_VALUE_ABSOLUTE ? 0 : im->base[r.index_value]);
		switch (r.type) {
		case 1:  wr32(at, (uint32_t)value); break;
		case 4:  wr16(at, (uint16_t)value); break;
		case 5:  wr16(at, (uint16_t)(value >> 16)); break;
		case 6:  wr16(at, (uint16_t)((value + 0x8000) >> 16)); break;
		case 10: wr32(at, (rd32(at) & ~0x03FFFFFCu) | ((uint32_t)(value - site) & 0x03FFFFFCu)); break;
		case 11: wr32(at, (rd32(at) & ~0xFFFCu) | ((uint32_t)(value - site) & 0xFFFCu)); break;
		case 38: wr64(at, value); break;
		case 44: wr64(at, value - site); break;
		case 57: wr16(at, (uint16_t)((rd16(at) & 3) | (value & 0xFFFC))); break;
		default:
			err("load simulation (%s): relocation %zu has type %u, which the loader cannot apply", layout, i, r.type);
			return 0;
		}
	}
	return 1;
}

static void img_free(Image *im)
{
	size_t i;
	for (i = 0; i < im->elf->nloads; i++) free(im->mem[i]);
	free(im->mem);
	free(im->base);
	free(im->len);
}

static void simulate(const Elf *elf, const Phdr *rela, uint64_t mi_vaddr,
		     const LibRecord *recs, size_t nrecs, size_t *nexports, size_t *ndesc)
{
	const Shdr *opd = elf_section(elf, ".opd");
	int layout;

	*nexports = *ndesc = 0;
	for (layout = 0; layout < 2; layout++) {
		const char *lname = layout == 0 ? "code below data" : "data below code";
		uint64_t *base = xmalloc(sizeof(uint64_t) * elf->nloads);
		uint64_t mi_ea;
		uint32_t toc;
		size_t i, k;
		int mi_seg = load_index_of_vaddr(elf, mi_vaddr);
		Image im;

		for (i = 0; i < elf->nloads; i++) {
			size_t slot = layout == 0 ? i : elf->nloads - 1 - i;
			base[i] = 0x10000000 + slot * 0x10000000 + 0x10000 * (layout + 1);
		}
		if (mi_seg < 0 || !img_load(&im, elf, base, rela, lname)) {
			free(base);
			return;
		}
		mi_ea = base[mi_seg] + (mi_vaddr - elf->loads[mi_seg].p_vaddr);
		if (!img_rd32(&im, mi_ea + MI_TOC, &toc)) {
			err("load simulation (%s): cannot read the module TOC", lname);
			goto next;
		}
		/* r2 reaches toc-0x8000 .. toc+0x7fff; that window must reach module
		   data.  (ld aligns .TOC. to 256 bytes, so toc-0x8000 itself can fall
		   just below the data segment.) */
		{
			int reach = 0;
			for (i = 0; i < elf->nloads; i++)
				if ((elf->loads[i].p_flags & PF_W) && base[i] < (uint64_t)toc + 0x8000 &&
				    base[i] + elf->loads[i].p_memsz > (uint64_t)toc - 0x8000)
					reach = 1;
			if (!reach)
				err("load simulation (%s): the relocated module TOC 0x%x does not reach any writable "
				    "segment of the module", lname, toc);
		}

		/* Every function export resolves to {code, toc}. */
		for (k = 0; k < nrecs; k++) {
			const LibRecord *rec = &recs[k];
			int rseg = load_index_of_vaddr(elf, rec->vaddr);
			uint32_t addrs;
			if (rseg < 0 || !img_rd32(&im, base[rseg] + (rec->vaddr - elf->loads[rseg].p_vaddr) + LR_ADDRS, &addrs)) {
				err("load simulation (%s): export record at 0x%llx is unreadable", lname,
				    (unsigned long long)rec->vaddr);
				continue;
			}
			for (i = 0; i < rec->num_func; i++) {
				uint32_t desc, code, dtoc, nid = 0;
				int ok;
				nid = mem32(elf, (uint64_t)rec->nids_ptr + i * 4, &ok);
				if (!img_rd32(&im, (uint64_t)addrs + i * 4, &desc)) {
					err("load simulation (%s): export NID 0x%08x: address table entry is unreadable", lname, nid);
					continue;
				}
				if (!img_rd32(&im, desc, &code) || !img_rd32(&im, (uint64_t)desc + 4, &dtoc)) {
					err("load simulation (%s): export NID 0x%08x points at 0x%x, outside the module",
					    lname, nid, desc);
					continue;
				}
				if (!img_is_code(&im, code))
					err("load simulation (%s): export NID 0x%08x resolves to code address 0x%x, which is "
					    "not in an executable segment (unfilled or unrelocated descriptor: the export "
					    "must point at descriptor + 16, filled by prxgen build)", lname, nid, code);
				if (dtoc != toc)
					err("load simulation (%s): export NID 0x%08x resolves to TOC 0x%x, but the module "
					    "TOC is 0x%x", lname, nid, dtoc, toc);
				if (layout == 0) (*nexports)++;
			}
		}

		/* Every descriptor: code, TOC and the compact pair agree after loading. */
		if (opd && opd->sh_size && opd->sh_size % OPD_ENTRY_SIZE == 0) {
			int oseg = load_index_of_vaddr(elf, opd->sh_addr);
			for (i = 0; oseg >= 0 && i < opd->sh_size; i += OPD_ENTRY_SIZE) {
				uint64_t ea = base[oseg] + (opd->sh_addr + i - elf->loads[oseg].p_vaddr);
				uint64_t code64, toc64;
				uint32_t c32, t32;
				if (!img_rd64(&im, ea, &code64) || !img_rd64(&im, ea + 8, &toc64) ||
				    !img_rd32(&im, ea + OPD_COMPACT_OFF, &c32) || !img_rd32(&im, ea + OPD_COMPACT_OFF + 4, &t32)) {
					err("load simulation (%s): descriptor at 0x%llx is unreadable", lname,
					    (unsigned long long)(opd->sh_addr + i));
					continue;
				}
				if (!img_is_code(&im, code64))
					err("load simulation (%s): descriptor at 0x%llx: code doubleword 0x%llx is not in an "
					    "executable segment", lname, (unsigned long long)(opd->sh_addr + i),
					    (unsigned long long)code64);
				if (toc64 != toc)
					err("load simulation (%s): descriptor at 0x%llx: TOC doubleword 0x%llx is not the "
					    "module TOC 0x%x (R_PPC64_TOC not bound to .TOC.)", lname,
					    (unsigned long long)(opd->sh_addr + i), (unsigned long long)toc64, toc);
				if (c32 != (uint32_t)code64 || t32 != toc)
					err("load simulation (%s): descriptor at 0x%llx: compact word {0x%x, 0x%x} does not "
					    "match {code 0x%x, toc 0x%x} (not filled or not relocated by prxgen build)",
					    lname, (unsigned long long)(opd->sh_addr + i), c32, t32, (uint32_t)code64, toc);
				if (layout == 0) (*ndesc)++;
			}
		}
next:
		img_free(&im);
		free(base);
	}
}

int cmd_check(const char *input)
{
	size_t size, i, nrecs = 0, nexports = 0, ndesc = 0, nrela = 0;
	uint8_t *data = read_file(input, &size);
	Elf elf;
	const Phdr *seg0, *rela = NULL;
	uint64_t mi_vaddr, exports_start, exports_end, imports_start, imports_end;
	int64_t mi;
	LibRecord *recs = NULL;
	char name[MI_NAME_LEN + 1];
	int ok;

	elf_parse(&elf, data, size, input);
	printf("prxgen check: %s\n", input);

	if (elf.e_type != ET_SCE_PPURELEXEC) err("e_type is 0x%x, want 0xFFA4", elf.e_type);
	if (data[7] != ELFOSABI_LV2) err("EI_OSABI is 0x%02x, want 0x66", data[7]);
	if (rd64(data + 24) != 0)
		warn("e_entry is 0x%llx; the PRX loader never reads it, zero is the convention",
		     (unsigned long long)rd64(data + 24));

	if (elf.nloads == 0) die("no PT_LOAD segments");
	if (elf.phdrs[0].p_type != PT_LOAD) err("program header 0 is not PT_LOAD; the module info lookup indexes it");
	printf("  segments       %zu PT_LOAD\n", elf.nloads);
	for (i = 0; i < elf.nloads; i++) {
		const Phdr *p = &elf.loads[i];
		printf("    [%zu] off 0x%llx vaddr 0x%llx filesz 0x%llx memsz 0x%llx flags 0x%08x\n", i,
		       (unsigned long long)p->p_offset, (unsigned long long)p->p_vaddr,
		       (unsigned long long)p->p_filesz, (unsigned long long)p->p_memsz, p->p_flags);
		if (!(p->p_flags & PF_SPU_R))
			err("segment %zu flags 0x%08x lack the SPU read bit 0x%08x; retail Lv-2 refuses to load the "
			    "module (0x80010007)", i, p->p_flags, PF_SPU_R);
		if ((p->p_flags & PF_W) && !(p->p_flags & PF_SPU_W))
			err("segment %zu is writable (flags 0x%08x) but lacks the SPU write bit 0x%08x that every "
			    "shipped data segment carries (0x00600006)", i, p->p_flags, PF_SPU_W);
		if ((p->p_flags & PF_W) && (p->p_flags & PF_X))
			err("segment %zu is both writable and executable (flags 0x%08x); retail Lv-2 freezes a module "
			    "that writes its own .data/.bss in such a segment", i, p->p_flags);
	}

	/* module info */
	seg0 = &elf.phdrs[0];
	if (seg0->p_paddr == 0)
		err("PHDR[0].p_paddr is 0: the loader logs 'PRX library info not found' and the module exports nothing");
	mi_vaddr = seg0->p_vaddr + (seg0->p_paddr - seg0->p_offset);
	mi = mem_offset_of_vaddr(&elf, mi_vaddr);
	if (mi < 0 || (uint64_t)mi + MODULE_INFO_SIZE > size) {
		err("the module info address 0x%llx implied by p_paddr is not inside the image",
		    (unsigned long long)mi_vaddr);
		return finish();
	}
	memcpy(name, data + mi + MI_NAME, MI_NAME_LEN);
	name[MI_NAME_LEN] = 0;
	exports_start = rd32(data + mi + MI_EXPORTS_START);
	exports_end = rd32(data + mi + MI_EXPORTS_END);
	imports_start = rd32(data + mi + MI_IMPORTS_START);
	imports_end = rd32(data + mi + MI_IMPORTS_END);
	printf("  module info    vaddr 0x%llx name '%s' v%u.%u attributes 0x%04x\n",
	       (unsigned long long)mi_vaddr, name, data[mi + MI_VERSION + 1], data[mi + MI_VERSION],
	       rd16(data + mi + MI_ATTRIBUTES));
	printf("    toc 0x%x  exports 0x%llx..0x%llx  imports 0x%llx..0x%llx\n", rd32(data + mi + MI_TOC),
	       (unsigned long long)exports_start, (unsigned long long)exports_end,
	       (unsigned long long)imports_start, (unsigned long long)imports_end);
	if (!name[0]) warn("the module name is empty; pass --name at build time");
	if (exports_start > exports_end) err("exports_start is above exports_end");
	if (imports_start > imports_end) err("imports_start is above imports_end");

	/* relocation segment */
	for (i = 0; i < elf.e_phnum; i++)
		if (elf.phdrs[i].p_type == PT_SCE_PPURELA) {
			rela = &elf.phdrs[i];
			nrela++;
		}
	if (nrela == 0) {
		err("no 0x700000A4 relocation segment: nothing would be relocated, and the module info's own "
		    "pointers would be read as link-time addresses");
	} else if (nrela > 1) {
		err("%zu 0x700000A4 segments; expected exactly one", nrela);
		rela = NULL;
	} else if (rela->p_offset > size || rela->p_filesz > size - rela->p_offset) {
		err("relocation segment runs past the end of the file");
		rela = NULL;
	} else {
		size_t count = rela->p_filesz / PRX_RELOC_SIZE;
		int mi_hits = 0;
		uint32_t bad[16];
		size_t nbad = 0, k;
		if (rela->p_filesz % PRX_RELOC_SIZE)
			err("relocation segment is %llu bytes, not a multiple of %d",
			    (unsigned long long)rela->p_filesz, PRX_RELOC_SIZE);
		printf("  relocations    %zu entries\n", count);
		for (i = 0; i < count; i++) {
			PrxReloc r;
			reloc_read(data + rela->p_offset + i * PRX_RELOC_SIZE, &r);
			if (!type_accepted(r.type)) {
				for (k = 0; k < nbad && bad[k] != r.type; k++)
					;
				if (k == nbad && nbad < 16) bad[nbad++] = r.type;
			}
			if (r.index_addr >= elf.nloads) {
				err("relocation %zu names segment %u, but the module has %zu", i, r.index_addr, elf.nloads);
			} else {
				const Phdr *p = &elf.loads[r.index_addr];
				uint64_t addr = p->p_vaddr + r.offset;
				if (r.offset >= ((p->p_memsz + 0xFF) & ~(uint64_t)0xFF))
					err("relocation %zu offset 0x%llx is past segment %u (size 0x%llx); the loader "
					    "throws rather than skipping", i, (unsigned long long)r.offset, r.index_addr,
					    (unsigned long long)p->p_memsz);
				if (addr >= mi_vaddr && addr < mi_vaddr + MODULE_INFO_SIZE) mi_hits++;
			}
			if (r.index_value != INDEX_VALUE_ABSOLUTE && r.index_value >= elf.nloads)
				err("relocation %zu takes its base from segment %u, which does not exist", i, r.index_value);
		}
		for (k = 0; k < nbad; k++)
			err("relocation type %u is not in the loader's accepted set 1/4/5/6/10/11/38/44/57", bad[k]);
		if (mi_hits < 5)
			err("only %d of the module info block's 5 pointer fields are relocated; the loader reads "
			    "them after relocation", mi_hits);
		else
			printf("  module info    %d relocated pointer fields\n", mi_hits);
	}

	/* export records */
	if (exports_end > exports_start) {
		int have_start = 0;
		nrecs = walk_records(&elf, exports_start, exports_end, &recs);
		printf("  exports        %zu record(s)\n", nrecs);
		for (i = 0; i < nrecs; i++) {
			const LibRecord *rec = &recs[i];
			int is_lib = (rec->attributes & LIB_ATTR_LIBRARY) != 0;
			int is_mgmt = !is_lib && (rec->attributes & LIB_ATTR_MANAGEMENT);
			uint64_t j;
			printf("    @0x%llx size 0x%x attr 0x%04x func %u var %u tls %u  ", (unsigned long long)rec->vaddr,
			       rec->size, rec->attributes, rec->num_func, rec->num_var, rec->num_tlsvar);
			if (is_mgmt) printf("management\n");
			else if (is_lib) printf("library '%s'\n", record_name(&elf, rec->name_ptr));
			else printf("SKIPPED\n");

			if (rec->size != EXPORT_RECORD_SIZE)
				err("export record at 0x%llx declares size 0x%x; export records must be 0x%x bytes. Retail "
				    "Lv-2 walks .lib.ent in fixed 0x1c steps, so sys_prx_start_module hangs",
				    (unsigned long long)rec->vaddr, rec->size, EXPORT_RECORD_SIZE);
			if (!is_lib && !is_mgmt)
				err("export record at 0x%llx has attributes 0x%04x: neither 0x0001 (named library) nor "
				    "0x8000 (management), so the loader skips it in silence",
				    (unsigned long long)rec->vaddr, rec->attributes);
			if (rec->num_tlsvar)
				warn("export record at 0x%llx declares %u TLS vars; the loader logs an error and ignores them",
				     (unsigned long long)rec->vaddr, rec->num_tlsvar);
			for (j = 0; j < (uint64_t)rec->num_func + rec->num_var; j++) {
				uint32_t nid = mem32(&elf, rec->nids_ptr + j * 4, &ok), target;
				int ok2;
				target = mem32(&elf, rec->addrs_ptr + j * 4, &ok2);
				if (!ok || !ok2) {
					err("export record at 0x%llx: NID/address table entry %llu is outside the image",
					    (unsigned long long)rec->vaddr, (unsigned long long)j);
					continue;
				}
				if (j < rec->num_func) {
					if (is_mgmt && nid == NID_MODULE_START) have_start = 1;
					if (target == 0 || mem_offset_of_vaddr(&elf, target) < 0)
						err("export record at 0x%llx: function NID 0x%08x points at 0x%x, which is not "
						    "inside the image; the loader throws on it", (unsigned long long)rec->vaddr,
						    nid, target);
				}
			}
		}
		if (!have_start)
			warn("no management record exports module_start (NID 0xBC9A0086); the module will load but "
			     "nothing runs at start");
	} else {
		warn("the module exports nothing");
	}

	/* import records */
	if (imports_end > imports_start) {
		LibRecord *irecs;
		size_t n = walk_records(&elf, imports_start, imports_end, &irecs);
		printf("  imports        %zu record(s)\n", n);
		for (i = 0; i < n; i++) {
			printf("    @0x%llx '%s' func %u var %u\n", (unsigned long long)irecs[i].vaddr,
			       record_name(&elf, irecs[i].name_ptr), irecs[i].num_func, irecs[i].num_var);
			if (irecs[i].size != IMPORT_RECORD_SIZE)
				err("import record at 0x%llx declares size 0x%x; import records are 0x%x bytes",
				    (unsigned long long)irecs[i].vaddr, irecs[i].size, IMPORT_RECORD_SIZE);
			if (!irecs[i].num_func && !irecs[i].num_var)
				warn("import record at 0x%llx declares no functions; num_func is filled in by prxgen build",
				     (unsigned long long)irecs[i].vaddr);
		}
		free(irecs);
	}

	/* load simulation */
	if (rela) {
		int before = nerrors;
		simulate(&elf, rela, mi_vaddr, recs, nrecs, &nexports, &ndesc);
		if (nerrors == before)
			printf("  simulation     2 layouts: %zu function export(s) and %zu descriptor(s) resolve to "
			       "code and the module TOC\n", nexports, ndesc);
	}

	free(recs);
	ok = finish();
	elf_free(&elf);
	free(data);
	return ok;
}
