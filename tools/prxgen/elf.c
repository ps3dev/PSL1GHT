/* elf.c - minimal big-endian ELF64 reader for PPC64 Lv-2 objects. */

#include <stdlib.h>
#include <string.h>

#include "prxgen.h"

static const char *safe_cstr(const uint8_t *data, size_t size, uint64_t off)
{
	if (off >= size) return "";
	if (!memchr(data + off, 0, size - off)) return "";
	return (const char *)data + off;
}

const char *cstr_at(const Elf *elf, int64_t off)
{
	if (off < 0) return "";
	return safe_cstr(elf->data, elf->size, (uint64_t)off);
}

static int in_file(const Elf *elf, uint64_t off, uint64_t len)
{
	return off <= elf->size && len <= elf->size - off;
}

void elf_parse(Elf *elf, uint8_t *data, size_t size, const char *path)
{
	uint16_t phentsize, shentsize, shstrndx;
	uint64_t shoff;
	size_t i;

	memset(elf, 0, sizeof(*elf));
	elf->data = data;
	elf->size = size;

	if (size < EHDR_SIZE) die("%s: file is too small to be an ELF (%zu bytes)", path, size);
	if (memcmp(data, "\x7f" "ELF", 4) != 0) die("%s: not an ELF file (bad magic)", path);
	if (data[4] != 2) die("%s: not ELFCLASS64 (EI_CLASS = %u)", path, data[4]);
	if (data[5] != 2) die("%s: not big-endian (EI_DATA = %u); the PRX loader accepts big-endian only", path, data[5]);
	if (rd16(data + 18) != EM_PPC64) die("%s: not EM_PPC64 (e_machine = %u)", path, rd16(data + 18));

	elf->e_type = rd16(data + 16);
	elf->e_phoff = rd64(data + 32);
	shoff = rd64(data + 40);
	phentsize = rd16(data + 54);
	elf->e_phnum = rd16(data + 56);
	shentsize = rd16(data + 58);
	elf->e_shnum = rd16(data + 60);
	shstrndx = rd16(data + 62);

	if (elf->e_phnum && phentsize != PHDR_SIZE) die("%s: unexpected e_phentsize %u (want %d)", path, phentsize, PHDR_SIZE);
	if (elf->e_shnum && shentsize != SHDR_SIZE) die("%s: unexpected e_shentsize %u (want %d)", path, shentsize, SHDR_SIZE);

	elf->phdrs = xmalloc(sizeof(Phdr) * elf->e_phnum);
	elf->loads = xmalloc(sizeof(Phdr) * elf->e_phnum);
	for (i = 0; i < elf->e_phnum; i++) {
		uint64_t off = elf->e_phoff + i * PHDR_SIZE;
		const uint8_t *b;
		Phdr *p = &elf->phdrs[i];
		if (!in_file(elf, off, PHDR_SIZE)) die("%s: program header %zu runs past end of file", path, i);
		b = data + off;
		p->p_type = rd32(b);
		p->p_flags = rd32(b + 4);
		p->p_offset = rd64(b + 8);
		p->p_vaddr = rd64(b + 16);
		p->p_paddr = rd64(b + 24);
		p->p_filesz = rd64(b + 32);
		p->p_memsz = rd64(b + 40);
		p->p_align = rd64(b + 48);
		if (p->p_type == PT_LOAD) elf->loads[elf->nloads++] = *p;
	}

	elf->shdrs = xmalloc(sizeof(Shdr) * elf->e_shnum);
	for (i = 0; i < elf->e_shnum; i++) {
		uint64_t off = shoff + i * SHDR_SIZE;
		const uint8_t *b;
		Shdr *s = &elf->shdrs[i];
		if (!in_file(elf, off, SHDR_SIZE)) die("%s: section header %zu runs past end of file", path, i);
		b = data + off;
		s->name = (const char *)(uintptr_t)rd32(b); /* resolved below */
		s->sh_type = rd32(b + 4);
		s->sh_flags = rd64(b + 8);
		s->sh_addr = rd64(b + 16);
		s->sh_offset = rd64(b + 24);
		s->sh_size = rd64(b + 32);
		s->sh_link = rd32(b + 40);
		s->sh_info = rd32(b + 44);
	}
	if (elf->e_shnum) {
		uint64_t stroff;
		if (shstrndx >= elf->e_shnum) die("%s: e_shstrndx points outside the section header table", path);
		stroff = elf->shdrs[shstrndx].sh_offset;
		for (i = 0; i < elf->e_shnum; i++) {
			uint32_t nameoff = (uint32_t)(uintptr_t)elf->shdrs[i].name;
			elf->shdrs[i].name = safe_cstr(data, size, stroff + nameoff);
		}
	}

	for (i = 0; i < elf->e_shnum; i++) {
		const Shdr *st = &elf->shdrs[i], *str;
		size_t j, n;
		if (st->sh_type != SHT_SYMTAB) continue;
		if (st->sh_link >= elf->e_shnum) die("%s: .symtab sh_link does not name a string table", path);
		if (!in_file(elf, st->sh_offset, st->sh_size)) die("%s: .symtab runs past end of file", path);
		str = &elf->shdrs[st->sh_link];
		n = st->sh_size / SYM_SIZE;
		elf->syms = xmalloc(sizeof(Sym) * n);
		for (j = 0; j < n; j++) {
			const uint8_t *b = data + st->sh_offset + j * SYM_SIZE;
			elf->syms[j].name = safe_cstr(data, size, str->sh_offset + rd32(b));
			elf->syms[j].st_bind = b[4] >> 4;
			elf->syms[j].st_shndx = rd16(b + 6);
			elf->syms[j].st_value = rd64(b + 8);
		}
		elf->nsyms = n;
		break;
	}
}

void elf_free(Elf *elf)
{
	free(elf->phdrs);
	free(elf->loads);
	free(elf->shdrs);
	free(elf->syms);
	memset(elf, 0, sizeof(*elf));
}

const Shdr *elf_section(const Elf *elf, const char *name)
{
	size_t i;
	for (i = 0; i < elf->e_shnum; i++)
		if (strcmp(elf->shdrs[i].name, name) == 0) return &elf->shdrs[i];
	return NULL;
}

const Sym *elf_symbol(const Elf *elf, const char *name)
{
	size_t i;
	for (i = 0; i < elf->nsyms; i++)
		if (strcmp(elf->syms[i].name, name) == 0) return &elf->syms[i];
	return NULL;
}

int phdr_contains(const Phdr *p, uint64_t addr)
{
	return p->p_memsz > 0 && addr >= p->p_vaddr && addr - p->p_vaddr < p->p_memsz;
}

int load_index_of_vaddr(const Elf *elf, uint64_t addr)
{
	size_t i;
	for (i = 0; i < elf->nloads; i++)
		if (phdr_contains(&elf->loads[i], addr)) return (int)i;
	return -1;
}

int64_t file_offset_of_vaddr(const Elf *elf, uint64_t addr)
{
	size_t i;
	for (i = 0; i < elf->nloads; i++) {
		const Phdr *p = &elf->loads[i];
		if (addr >= p->p_vaddr && addr - p->p_vaddr < p->p_filesz)
			return (int64_t)(p->p_offset + (addr - p->p_vaddr));
	}
	return -1;
}

int64_t mem_offset_of_vaddr(const Elf *elf, uint64_t addr)
{
	int i = load_index_of_vaddr(elf, addr);
	if (i < 0) return -1;
	return (int64_t)(elf->loads[i].p_offset + (addr - elf->loads[i].p_vaddr));
}

Rela *elf_allocated_relas(const Elf *elf, size_t *count)
{
	Rela *out = NULL;
	size_t n = 0, cap = 0, i, j;

	for (i = 0; i < elf->e_shnum; i++) {
		const Shdr *sh = &elf->shdrs[i];
		if (sh->sh_type != SHT_RELA) continue;
		if (sh->sh_info >= elf->e_shnum) continue;
		if (!(elf->shdrs[sh->sh_info].sh_flags & SHF_ALLOC)) continue; /* .rela.debug_* */
		if (!in_file(elf, sh->sh_offset, sh->sh_size)) die("%s runs past end of file", sh->name);
		for (j = 0; j < sh->sh_size / RELA_SIZE; j++) {
			const uint8_t *b = elf->data + sh->sh_offset + j * RELA_SIZE;
			uint64_t info = rd64(b + 8);
			if (n == cap) {
				cap = cap ? cap * 2 : 256;
				out = xrealloc(out, sizeof(Rela) * cap);
			}
			out[n].target = sh->sh_info;
			out[n].r_offset = rd64(b);
			out[n].r_sym = (uint32_t)(info >> 32);
			out[n].r_type = (uint32_t)info;
			out[n].r_addend = (int64_t)rd64(b + 16);
			n++;
		}
	}
	*count = n;
	return out;
}

int elf_has_merged_rela(const Elf *elf)
{
	size_t i;
	for (i = 0; i < elf->e_shnum; i++) {
		const Shdr *s = &elf->shdrs[i];
		if (s->sh_type == SHT_RELA && (!strcmp(s->name, ".rela.dyn") || !strcmp(s->name, ".rel.dyn")))
			return 1;
	}
	return 0;
}
