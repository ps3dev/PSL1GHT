/*
 * reloc.c - ELF R_PPC64_* relocations -> Lv-2 PRX relocation records.
 *
 * A PRX relocation record says: take LOAD segment `index_value's runtime base,
 * add `ptr', and write the result into LOAD segment `index_addr' at `offset',
 * encoded per `type'.  The loader does the encoding (HA carry, DS masking,
 * PC-relative subtraction), so `ptr' is always the plain value.
 *
 * Each LOAD segment gets its own base, so every relocation is judged on what
 * actually moves together:
 *   - absolute values are emitted against the segment holding their target;
 *   - a branch (REL24/REL14) is dropped when the instruction and the code it
 *     reaches share a segment (the symbol of a `bl' is the callee's descriptor
 *     in .opd, so the target is decoded from the linked instruction);
 *   - a TOC-relative access (TOC16*, GOT16*) is dropped when its target is in
 *     the TOC's segment;
 *   - other PC-relative forms are dropped within a segment; across segments
 *     only REL64 has a loader encoding.
 *
 * PSL1GHT specifics (24-byte ELFv1 descriptors):
 *   - R_PPC64_TOC (a descriptor's TOC doubleword) has no symbol; its value is
 *     .TOC. itself, emitted against the TOC's segment;
 *   - every .opd entry gets its third doubleword filled with the 32-bit
 *     {code, toc} pair the loader and import trampolines read, and an ADDR32
 *     relocation for each half.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "prxgen.h"

enum {
	R_PPC64_NONE = 0, R_PPC64_ADDR32 = 1, R_PPC64_ADDR24 = 2, R_PPC64_ADDR16 = 3,
	R_PPC64_ADDR16_LO = 4, R_PPC64_ADDR16_HI = 5, R_PPC64_ADDR16_HA = 6, R_PPC64_ADDR14 = 7,
	R_PPC64_ADDR14_BRTAKEN = 8, R_PPC64_ADDR14_BRNTAKEN = 9, R_PPC64_REL24 = 10,
	R_PPC64_REL14 = 11, R_PPC64_REL14_BRTAKEN = 12, R_PPC64_REL14_BRNTAKEN = 13,
	R_PPC64_GOT16 = 14, R_PPC64_GOT16_LO = 15, R_PPC64_GOT16_HI = 16, R_PPC64_GOT16_HA = 17,
	R_PPC64_REL32 = 26, R_PPC64_SECTOFF = 33, R_PPC64_SECTOFF_LO = 34, R_PPC64_SECTOFF_HI = 35,
	R_PPC64_SECTOFF_HA = 36, R_PPC64_ADDR64 = 38, R_PPC64_ADDR16_HIGHER = 39,
	R_PPC64_ADDR16_HIGHERA = 40, R_PPC64_ADDR16_HIGHEST = 41, R_PPC64_ADDR16_HIGHESTA = 42,
	R_PPC64_UADDR64 = 43, R_PPC64_REL64 = 44, R_PPC64_TOC16 = 47, R_PPC64_TOC16_LO = 48,
	R_PPC64_TOC16_HI = 49, R_PPC64_TOC16_HA = 50, R_PPC64_TOC = 51, R_PPC64_ADDR16_DS = 56,
	R_PPC64_ADDR16_LO_DS = 57, R_PPC64_TOC16_DS = 63, R_PPC64_TOC16_LO_DS = 64,
	R_PPC64_TLS_FIRST = 67, R_PPC64_TLS_LAST = 112,
	R_PPC64_GOT16_DS = 91, R_PPC64_GOT16_LO_DS = 92,
	R_PPC64_REL16 = 249, R_PPC64_REL16_LO = 250, R_PPC64_REL16_HI = 251, R_PPC64_REL16_HA = 252
};

/* Loader relocation types. */
enum { PRX_ADDR32 = 1, PRX_ADDR16_LO = 4, PRX_ADDR16_HI = 5, PRX_ADDR16_HA = 6,
       PRX_ADDR64 = 38, PRX_REL64 = 44, PRX_ADDR16_LO_DS = 57 };

typedef enum {
	C_UNSUPPORTED, C_IGNORE, C_ABSOLUTE, C_TOC_BASE, C_BRANCH24, C_BRANCH14,
	C_TOC_RELATIVE, C_GOT_RELATIVE, C_PC_RELATIVE, C_PC_RELATIVE_REL64
} Class;

static Class classify(uint32_t t, uint32_t *prx_type)
{
	switch (t) {
	case R_PPC64_NONE: return C_IGNORE;
	case R_PPC64_ADDR32: *prx_type = PRX_ADDR32; return C_ABSOLUTE;
	case R_PPC64_ADDR16_LO: *prx_type = PRX_ADDR16_LO; return C_ABSOLUTE;
	case R_PPC64_ADDR16_HI: *prx_type = PRX_ADDR16_HI; return C_ABSOLUTE;
	case R_PPC64_ADDR16_HA: *prx_type = PRX_ADDR16_HA; return C_ABSOLUTE;
	case R_PPC64_ADDR64: case R_PPC64_UADDR64: *prx_type = PRX_ADDR64; return C_ABSOLUTE;
	case R_PPC64_ADDR16_LO_DS: *prx_type = PRX_ADDR16_LO_DS; return C_ABSOLUTE;
	case R_PPC64_TOC: *prx_type = PRX_ADDR64; return C_TOC_BASE;
	case R_PPC64_REL24: return C_BRANCH24;
	case R_PPC64_REL14: case R_PPC64_REL14_BRTAKEN: case R_PPC64_REL14_BRNTAKEN: return C_BRANCH14;
	case R_PPC64_TOC16: case R_PPC64_TOC16_LO: case R_PPC64_TOC16_HI: case R_PPC64_TOC16_HA:
	case R_PPC64_TOC16_DS: case R_PPC64_TOC16_LO_DS: return C_TOC_RELATIVE;
	case R_PPC64_GOT16: case R_PPC64_GOT16_LO: case R_PPC64_GOT16_HI: case R_PPC64_GOT16_HA:
	case R_PPC64_GOT16_DS: case R_PPC64_GOT16_LO_DS: return C_GOT_RELATIVE;
	case R_PPC64_REL64: return C_PC_RELATIVE_REL64;
	case R_PPC64_REL32: case R_PPC64_REL16: case R_PPC64_REL16_LO: case R_PPC64_REL16_HI:
	case R_PPC64_REL16_HA: return C_PC_RELATIVE;
	case R_PPC64_SECTOFF: case R_PPC64_SECTOFF_LO: case R_PPC64_SECTOFF_HI:
	case R_PPC64_SECTOFF_HA: return C_IGNORE; /* section-relative: invariant */
	default: return C_UNSUPPORTED;
	}
}

static const char *type_name(uint32_t t)
{
	switch (t) {
	case R_PPC64_ADDR24: return "R_PPC64_ADDR24";
	case R_PPC64_ADDR16: return "R_PPC64_ADDR16";
	case R_PPC64_ADDR14: return "R_PPC64_ADDR14";
	case R_PPC64_ADDR16_DS: return "R_PPC64_ADDR16_DS";
	case R_PPC64_ADDR16_HIGHER: return "R_PPC64_ADDR16_HIGHER";
	case R_PPC64_ADDR16_HIGHERA: return "R_PPC64_ADDR16_HIGHERA";
	case R_PPC64_ADDR16_HIGHEST: return "R_PPC64_ADDR16_HIGHEST";
	case R_PPC64_ADDR16_HIGHESTA: return "R_PPC64_ADDR16_HIGHESTA";
	default:
		if (t >= R_PPC64_TLS_FIRST && t <= R_PPC64_TLS_LAST) return "TLS";
		return "unknown";
	}
}

void reloc_write(const PrxReloc *r, uint8_t *b)
{
	wr64(b, r->offset);
	wr16(b + 8, 0);
	b[10] = r->index_value;
	b[11] = r->index_addr;
	wr32(b + 12, r->type);
	wr64(b + 16, r->ptr);
}

void reloc_read(const uint8_t *b, PrxReloc *r)
{
	r->offset = rd64(b);
	r->index_value = b[10];
	r->index_addr = b[11];
	r->type = rd32(b + 12);
	r->ptr = rd64(b + 16);
}

static void push_reloc(RelocList *l, const PrxReloc *r)
{
	if (l->n == l->cap) {
		l->cap = l->cap ? l->cap * 2 : 256;
		l->v = xrealloc(l->v, sizeof(PrxReloc) * l->cap);
	}
	l->v[l->n++] = *r;
}

static void push_warning(Conversion *c, const char *msg)
{
	size_t i;
	for (i = 0; i < c->nwarnings; i++)
		if (!strcmp(c->warnings[i], msg)) return;
	c->warnings = xrealloc(c->warnings, sizeof(char *) * (c->nwarnings + 1));
	c->warnings[c->nwarnings] = xmalloc(strlen(msg) + 1);
	strcpy(c->warnings[c->nwarnings++], msg);
}

/* `addr' lies in p, counting one-past-the-end as inside (end markers). */
static int within_inclusive(const Phdr *p, uint64_t addr)
{
	return addr >= p->p_vaddr && addr - p->p_vaddr <= p->p_memsz;
}

static int segment_of_addr(const Elf *elf, uint64_t addr)
{
	size_t i;
	int s = load_index_of_vaddr(elf, addr);
	if (s >= 0) return s;
	for (i = 0; i < elf->nloads; i++)
		if (within_inclusive(&elf->loads[i], addr)) return (int)i;
	return -1;
}

static int is_real_section(uint16_t shndx)
{
	return shndx != SHN_ABS && shndx != SHN_UNDEF && shndx != SHN_COMMON;
}

/* The segment a symbol moves with: its own section first (.TOC. lies past
   the image on small modules), address containment as the fallback. */
static int symbol_segment(const Elf *elf, uint64_t value, uint16_t shndx)
{
	if (is_real_section(shndx) && shndx < elf->e_shnum) {
		const Shdr *sec = &elf->shdrs[shndx];
		if (sec->sh_flags & SHF_ALLOC) {
			int s = segment_of_addr(elf, sec->sh_addr);
			if (s >= 0) return s;
		}
	}
	return segment_of_addr(elf, value);
}

typedef struct { int present; uint64_t addr; int segment; } Toc;

static Toc find_toc(const Elf *elf)
{
	Toc t = { 0, 0, -1 };
	const Sym *sym = elf_symbol(elf, ".TOC.");
	const Shdr *got;
	int s;

	if (!sym) return t;
	t.present = 1;
	t.addr = sym->st_value;
	if (is_real_section(sym->st_shndx) && sym->st_shndx < elf->e_shnum &&
	    (elf->shdrs[sym->st_shndx].sh_flags & SHF_ALLOC) &&
	    (s = segment_of_addr(elf, elf->shdrs[sym->st_shndx].sh_addr)) >= 0) {
		t.segment = s;
		return t;
	}
	got = elf_section(elf, ".got");
	if (got && (s = segment_of_addr(elf, got->sh_addr)) >= 0) {
		t.segment = s;
		return t;
	}
	if ((s = segment_of_addr(elf, t.addr - 0x8000)) >= 0) {
		t.segment = s;
		return t;
	}
	if (elf->nloads == 1) {
		t.segment = 0;
		return t;
	}
	die("cannot tell which segment the TOC (.TOC. = 0x%llx) belongs to: there is no .got section "
	    "and the address is outside every PT_LOAD segment", (unsigned long long)t.addr);
}

static int64_t sign_extend(uint64_t v, int bits)
{
	int shift = 64 - bits;
	return (int64_t)(v << shift) >> shift;
}

static uint64_t branch_target(const Elf *elf, uint64_t site, int is24)
{
	int64_t off = file_offset_of_vaddr(elf, site);
	uint64_t insn;
	if (off < 0 || (uint64_t)off + 4 > elf->size)
		die("branch relocation at 0x%llx is not backed by file content", (unsigned long long)site);
	insn = rd32(elf->data + off);
	if (insn & 0x2)
		die("branch at 0x%llx (instruction 0x%08llx) is an absolute branch (AA set); a relocatable "
		    "module cannot contain one", (unsigned long long)site, (unsigned long long)insn);
	return site + (uint64_t)(is24 ? sign_extend(insn & 0x03FFFFFC, 26) : sign_extend(insn & 0xFFFC, 16));
}

static int cmp_reloc(const void *a, const void *b)
{
	const PrxReloc *x = a, *y = b;
	if (x->index_addr != y->index_addr) return x->index_addr < y->index_addr ? -1 : 1;
	if (x->offset != y->offset) return x->offset < y->offset ? -1 : 1;
	return 0;
}

static const PrxReloc *find_reloc(const RelocList *l, int seg, uint64_t offset)
{
	PrxReloc key;
	memset(&key, 0, sizeof(key));
	key.index_addr = (uint8_t)seg;
	key.offset = offset;
	return bsearch(&key, l->v, l->n, sizeof(PrxReloc), cmp_reloc);
}

/* Fill every descriptor's compact {code32, toc32} word and relocate it. */
static void process_opd(const Elf *elf, uint8_t *out, const Toc *toc, Conversion *conv)
{
	const Shdr *opd = elf_section(elf, ".opd");
	RelocList added = { NULL, 0, 0 };
	uint64_t i;
	size_t k;

	if (!opd || opd->sh_size == 0) return;
	if (!toc->present) die(".opd is present but the module defines no .TOC. symbol");
	if (opd->sh_size % OPD_ENTRY_SIZE)
		die(".opd is 0x%llx bytes, not a multiple of %d: prxgen expects 24-byte ELFv1 function "
		    "descriptors", (unsigned long long)opd->sh_size, OPD_ENTRY_SIZE);
	if (opd->sh_offset > elf->size || elf->size - opd->sh_offset < opd->sh_size)
		die(".opd runs past the end of the file");

	/* Look-ups run on the sorted conversion; new records go to `added' and are
	   merged afterwards, so the searched array never changes in the loop. */
	qsort(conv->relocs.v, conv->relocs.n, sizeof(PrxReloc), cmp_reloc);

	for (i = 0; i < opd->sh_size; i += OPD_ENTRY_SIZE) {
		uint64_t va = opd->sh_addr + i;
		uint8_t *e = out + opd->sh_offset + i;
		int seg = load_index_of_vaddr(elf, va);
		uint64_t off, code;
		const PrxReloc *rc, *rt;
		PrxReloc r;

		if (seg < 0) die(".opd entry at 0x%llx is not inside any PT_LOAD segment", (unsigned long long)va);
		off = va - elf->loads[seg].p_vaddr;
		rc = find_reloc(&conv->relocs, seg, off);
		rt = find_reloc(&conv->relocs, seg, off + 8);
		if (!rc || rc->type != PRX_ADDR64 || !rt || rt->type != PRX_ADDR64)
			die("function descriptor at 0x%llx has no relocated code and TOC doublewords; "
			    "link with -Wl,-q", (unsigned long long)va);
		if (rt->index_value != (uint8_t)toc->segment || rt->ptr != toc->addr - elf->loads[toc->segment].p_vaddr)
			die("function descriptor at 0x%llx does not use the module TOC", (unsigned long long)va);
		if (rd64(e + OPD_COMPACT_OFF) != 0)
			die("function descriptor at 0x%llx already has a non-zero third doubleword; run prxgen on "
			    "the link output, not after sprxlinker", (unsigned long long)va);

		code = rd64(e);
		if (code > 0xFFFFFFFFu || toc->addr > 0xFFFFFFFFu)
			die("function descriptor at 0x%llx: address does not fit 32 bits", (unsigned long long)va);
		wr32(e + OPD_COMPACT_OFF, (uint32_t)code);
		wr32(e + OPD_COMPACT_OFF + 4, (uint32_t)toc->addr);

		r = *rc;
		r.offset = off + OPD_COMPACT_OFF;
		r.type = PRX_ADDR32;
		push_reloc(&added, &r);
		r = *rt;
		r.offset = off + OPD_COMPACT_OFF + 4;
		r.type = PRX_ADDR32;
		push_reloc(&added, &r);
		conv->opd_entries++;
	}
	for (k = 0; k < added.n; k++) push_reloc(&conv->relocs, &added.v[k]);
	free(added.v);
}

void convert_relocs(const Elf *elf, uint8_t *out, Conversion *conv, int skip_descriptors)
{
	Rela *relas;
	size_t nrelas, i;
	Toc toc;
	uint32_t unsupported_type[64];
	size_t unsupported_count[64], nunsupported = 0;
	char msg[512];

	memset(conv, 0, sizeof(*conv));

	if (elf_has_merged_rela(elf))
		die("this ELF has a merged .rela.dyn/.rel.dyn section instead of per-target .rela.<section> "
		    "sections.\nLink modules with lv2-prx.ld, not lv2.ld: merging the relocation sections "
		    "destroys the sh_info that says which section each relocation patches.");
	if (elf->nsyms == 0)
		die("no symbol table: prxgen must run on the UNSTRIPPED link output.\n"
		    "-Wl,-q relocations reference .symtab; strip after prxgen, not before.");
	if (elf->nloads == 0) die("no PT_LOAD segments");
	if (elf->nloads > 255) die("%zu PT_LOAD segments; the segment index field is one byte", elf->nloads);

	toc = find_toc(elf);
	relas = elf_allocated_relas(elf, &nrelas);

	for (i = 0; i < nrelas; i++) {
		const Rela *ra = &relas[i];
		uint32_t prx_type = 0;
		Class c = classify(ra->r_type, &prx_type);
		const Sym *sym;
		uint64_t value, offset;
		int index_addr, s;
		PrxReloc r;

		if (c == C_UNSUPPORTED) {
			size_t k;
			for (k = 0; k < nunsupported && unsupported_type[k] != ra->r_type; k++)
				;
			if (k == nunsupported && nunsupported < 64) {
				unsupported_type[nunsupported] = ra->r_type;
				unsupported_count[nunsupported++] = 0;
			}
			if (k < 64) unsupported_count[k]++;
			continue;
		}

		index_addr = load_index_of_vaddr(elf, ra->r_offset);
		if (index_addr < 0)
			die("relocation at 0x%llx (section %s) is not inside any PT_LOAD segment",
			    (unsigned long long)ra->r_offset, elf->shdrs[ra->target].name);
		if (ra->r_sym >= elf->nsyms)
			die("relocation references symbol #%u, past the end of .symtab", ra->r_sym);
		sym = &elf->syms[ra->r_sym];
		if (sym->st_shndx == SHN_UNDEF && ra->r_sym != 0)
			die("unresolved symbol '%s' still referenced by a relocation at 0x%llx; a PRX must be "
			    "fully linked", sym->name, (unsigned long long)ra->r_offset);
		if (sym->st_shndx == SHN_COMMON)
			die("symbol '%s' is still COMMON; link with -fno-common", sym->name);

		value = sym->st_value + (uint64_t)ra->r_addend;
		offset = ra->r_offset - elf->loads[index_addr].p_vaddr;
		memset(&r, 0, sizeof(r));
		r.offset = offset;
		r.index_addr = (uint8_t)index_addr;
		r.type = prx_type;

		switch (c) {
		case C_IGNORE:
		case C_GOT_RELATIVE:
			conv->dropped++;
			break;

		case C_BRANCH24:
		case C_BRANCH14: {
			uint64_t target = branch_target(elf, ra->r_offset, c == C_BRANCH24);
			s = load_index_of_vaddr(elf, target);
			if (s == index_addr) { conv->dropped++; break; }
			if (s >= 0)
				die("branch at 0x%llx (relocation type %u, symbol '%s') reaches 0x%llx in segment %d, "
				    "but the branch itself is in segment %d. Segments load at independent addresses, "
				    "so this branch cannot be relocated", (unsigned long long)ra->r_offset, ra->r_type,
				    sym->name, (unsigned long long)target, s, index_addr);
			die("branch at 0x%llx (relocation type %u, symbol '%s') reaches 0x%llx, which is outside "
			    "every PT_LOAD segment", (unsigned long long)ra->r_offset, ra->r_type, sym->name,
			    (unsigned long long)target);
		}

		case C_TOC_RELATIVE:
			if (!toc.present)
				die("TOC-relative relocation (type %u) at 0x%llx, but the module defines no .TOC. symbol",
				    ra->r_type, (unsigned long long)ra->r_offset);
			s = symbol_segment(elf, value, sym->st_shndx);
			if (s == toc.segment) { conv->dropped++; break; }
			if (s >= 0)
				die("TOC-relative relocation (type %u) at 0x%llx reaches '%s' (0x%llx) in segment %d, "
				    "but the TOC (0x%llx) is in segment %d. Segments load at independent addresses, so "
				    "r2 plus a link-time offset would miss the target. Data the code addresses through "
				    "r2 must sit in the TOC's segment; lv2-prx.ld puts .rodata, .data and .bss there",
				    ra->r_type, (unsigned long long)ra->r_offset, sym->name, (unsigned long long)value,
				    s, (unsigned long long)toc.addr, toc.segment);
			die("TOC-relative relocation (type %u) at 0x%llx targets 0x%llx, which is outside every "
			    "PT_LOAD segment", ra->r_type, (unsigned long long)ra->r_offset, (unsigned long long)value);

		case C_PC_RELATIVE:
		case C_PC_RELATIVE_REL64:
			s = symbol_segment(elf, value, sym->st_shndx);
			if (s == index_addr) { conv->dropped++; break; }
			if (s < 0)
				die("relative relocation (type %u) at 0x%llx targets 0x%llx, which is outside every "
				    "PT_LOAD segment", ra->r_type, (unsigned long long)ra->r_offset, (unsigned long long)value);
			if (c != C_PC_RELATIVE_REL64)
				die("PC-relative relocation (type %u) at 0x%llx reaches '%s' in segment %d, but the site "
				    "is in segment %d. Segments load at independent addresses and the loader can only "
				    "re-encode a cross-segment R_PPC64_REL64, so this one cannot be relocated",
				    ra->r_type, (unsigned long long)ra->r_offset, sym->name, s, index_addr);
			r.type = PRX_REL64;
			r.index_value = (uint8_t)s;
			r.ptr = value - elf->loads[s].p_vaddr;
			push_reloc(&conv->relocs, &r);
			break;

		case C_TOC_BASE:
			/* The value of R_PPC64_TOC is .TOC. itself, whatever symbol (usually
			   none) the relocation names. */
			if (!toc.present)
				die("R_PPC64_TOC at 0x%llx, but the module defines no .TOC. symbol",
				    (unsigned long long)ra->r_offset);
			value = toc.addr + (uint64_t)ra->r_addend;
			r.index_value = (uint8_t)toc.segment;
			r.ptr = value - elf->loads[toc.segment].p_vaddr;
			push_reloc(&conv->relocs, &r);
			conv->toc_fixed++;
			break;

		case C_ABSOLUTE:
			if (!strcmp(sym->name, ".TOC.") && toc.present) {
				s = toc.segment;
			} else {
				s = symbol_segment(elf, value, sym->st_shndx);
				if (s < 0 && elf->nloads == 1) {
					snprintf(msg, sizeof(msg), "'%s' resolves to 0x%llx, outside the segment, but the "
						 "module has one PT_LOAD so it is relocated against that segment",
						 sym->name, (unsigned long long)value);
					push_warning(conv, msg);
					s = 0;
				}
			}
			if (s >= 0) {
				r.index_value = (uint8_t)s;
				r.ptr = value - elf->loads[s].p_vaddr;
			} else {
				snprintf(msg, sizeof(msg), "'%s' resolves to 0x%llx, outside every PT_LOAD segment; "
					 "emitting it as a fixed absolute value", sym->name, (unsigned long long)value);
				push_warning(conv, msg);
				r.index_value = INDEX_VALUE_ABSOLUTE;
				r.ptr = value;
			}
			if (offset >= ((elf->loads[index_addr].p_memsz + 0xFF) & ~(uint64_t)0xFF))
				die("relocation offset 0x%llx is outside segment %d (size 0x%llx); the Lv-2 loader "
				    "rejects this outright", (unsigned long long)offset, index_addr,
				    (unsigned long long)elf->loads[index_addr].p_memsz);
			push_reloc(&conv->relocs, &r);
			break;

		case C_UNSUPPORTED:
			break;
		}
	}
	free(relas);

	if (nunsupported) {
		size_t k;
		fprintf(stderr, "%s: error: relocation types the Lv-2 loader does not accept are present in "
			"this module:\n", prxgen_prog);
		for (k = 0; k < nunsupported; k++)
			fprintf(stderr, "  type %-4u (%-24s) x%zu\n", unsupported_type[k],
				type_name(unsupported_type[k]), unsupported_count[k]);
		fprintf(stderr, "Accepted types are 1/4/5/6/10/11/38/44/57. TLS relocations mean the module "
			"uses thread-local storage, which a PRX cannot have.\n");
		exit(1);
	}

	if (!skip_descriptors) process_opd(elf, out, &toc, conv);
	qsort(conv->relocs.v, conv->relocs.n, sizeof(PrxReloc), cmp_reloc);
}
