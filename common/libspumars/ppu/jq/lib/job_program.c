#include <string.h>

#include <mars/base.h>
#include <mars/error.h>

#include "mars/jq.h"

#include "elf.h"
#include "jq_internal_types.h"

#define MARS_JOB_EM_SPU				23

/* SPU relocation types */
#define R_SPU_NONE					0
#define R_SPU_ADDR10				1
#define R_SPU_ADDR16				2
#define R_SPU_ADDR16_HI				3
#define R_SPU_ADDR16_LO				4
#define R_SPU_ADDR18				5
#define R_SPU_ADDR32				6
#define R_SPU_REL16					7
#define R_SPU_ADDR7					8
#define R_SPU_REL9					9
#define R_SPU_REL9I					10
#define R_SPU_ADDR10I				11
#define R_SPU_ADDR16I				12
#define R_SPU_REL32					13
#define R_SPU_ADDR16X				14
#define R_SPU_PPU32					15
#define R_SPU_PPU64					16
#define R_SPU_ADD_PIC				17

/* LS a job's image and bss may take at most; submit checks it with the job's buffers */
#define MARS_JOB_PROGRAM_SIZE_MAX	MARS_JQ_LS_JOB_MAX

/* whether count entries of entsize bytes from offset lie in a file of size bytes */
static int in_file(uint32_t size, uint32_t offset, uint32_t count, uint32_t entsize)
{
	return offset <= size && (uint64_t)count * entsize <= size - offset;
}

static int elf_check(const Elf32_Ehdr *ehdr, uint32_t size)
{
	if (size < sizeof(Elf32_Ehdr))
		return MARS_ERROR_FORMAT;
	if (memcmp(ehdr->e_ident, "\177ELF", 4) ||
	    ehdr->e_ident[EI_CLASS] != ELFCLASS32)
		return MARS_ERROR_FORMAT;
	if (ehdr->e_machine != MARS_JOB_EM_SPU)
		return MARS_ERROR_FORMAT;
	if (ehdr->e_type != ET_EXEC && ehdr->e_type != ET_DYN)
		return MARS_ERROR_FORMAT;
	if (!ehdr->e_phnum || ehdr->e_phentsize < sizeof(Elf32_Phdr) ||
	    !in_file(size, ehdr->e_phoff, ehdr->e_phnum, ehdr->e_phentsize))
		return MARS_ERROR_FORMAT;

	return MARS_SUCCESS;
}

static const Elf32_Phdr *phdr_get(const Elf32_Ehdr *ehdr, int i)
{
	return (const Elf32_Phdr *)((const uint8_t *)ehdr + ehdr->e_phoff + i * ehdr->e_phentsize);
}

static const Elf32_Shdr *shdr_get(const Elf32_Ehdr *ehdr, uint32_t i)
{
	return (const Elf32_Shdr *)((const uint8_t *)ehdr + ehdr->e_shoff + i * ehdr->e_shentsize);
}

/*
 * Where an absolute relocation puts its value in the word at its offset: shifted right by shift,
 * into the bits of mask from lsb up. Returns 0 for a relocation that needs nothing when the
 * program moves (PC-relative ones), -1 for one that cannot be moved.
 */
static int reloc_field(uint32_t type, uint32_t *shift, uint32_t *mask, uint32_t *lsb,
		       int *is_signed)
{
	*shift = 0;
	*lsb = 7;
	*mask = 0x007fff80;
	*is_signed = 0;

	switch (type) {
	case R_SPU_NONE:
	case R_SPU_REL16:
	case R_SPU_REL9:
	case R_SPU_REL9I:
	case R_SPU_REL32:
	case R_SPU_ADD_PIC:
		return 0;
	case R_SPU_ADDR10:		/* lqd, stqd: a quadword address */
		*shift = 4;
		*lsb = 14;
		*mask = 0x00ffc000;
		return 1;
	case R_SPU_ADDR10I:
		*lsb = 14;
		*mask = 0x00ffc000;
		*is_signed = 1;
		return 1;
	case R_SPU_ADDR16:		/* lqa, stqa, bra, brasl: a word address */
		*shift = 2;
		return 1;
	case R_SPU_ADDR16_HI:	/* ilhu */
		*shift = 16;
		return 1;
	case R_SPU_ADDR16_LO:	/* iohl */
	case R_SPU_ADDR16X:
		return 1;
	case R_SPU_ADDR16I:
		*is_signed = 1;
		return 1;
	case R_SPU_ADDR18:		/* ila */
		*mask = 0x01ffff80;
		return 1;
	case R_SPU_ADDR7:
		*lsb = 14;
		*mask = 0x001fc000;
		return 1;
	case R_SPU_ADDR32:
		*lsb = 0;
		*mask = 0xffffffff;
		return 1;
	}

	/* R_SPU_PPU32, R_SPU_PPU64: addresses in main memory, which a job program has none of */
	return -1;
}

/* the field of value as the relocation puts it; 0 when value does not fit */
static int reloc_encode(uint32_t type, uint32_t value, uint32_t *field)
{
	uint32_t shift, mask, lsb, bits, max;
	int is_signed;

	if (reloc_field(type, &shift, &mask, &lsb, &is_signed) <= 0)
		return 0;

	bits = mask >> lsb;
	value >>= shift;

	/* the halves of ilhu and iohl take what they get; addresses are not negative */
	if (type != R_SPU_ADDR16_HI && type != R_SPU_ADDR16_LO && type != R_SPU_ADDR32) {
		max = is_signed ? bits >> 1 : bits;
		if (value > max)
			return 0;
	}

	*field = (value << lsb) & mask;

	return 1;
}

/*
 * Moves the program from LS address 0, as linked, to base: adds base to every address in it the
 * relocations the link kept (JOB_LDFLAGS links with --emit-relocs) name. The image holds the
 * loadable segments from address 0, its first file_size bytes from the file; the ELF is
 * elf_size bytes.
 */
static int relocate(const Elf32_Ehdr *ehdr, uint32_t elf_size, uint8_t *image, uint32_t file_size,
		    uint32_t base)
{
	const Elf32_Shdr *symtab = 0;
	uint32_t i, j;

	if (!ehdr->e_shoff || !ehdr->e_shnum || ehdr->e_shentsize < sizeof(Elf32_Shdr) ||
	    !in_file(elf_size, ehdr->e_shoff, ehdr->e_shnum, ehdr->e_shentsize))
		return MARS_ERROR_FORMAT;

	/* without its symbols a program has lost its relocations too, if it ever had them */
	for (i = 0; i < ehdr->e_shnum; i++) {
		if (shdr_get(ehdr, i)->sh_type == SHT_SYMTAB)
			symtab = shdr_get(ehdr, i);
	}
	if (!symtab || symtab->sh_entsize < sizeof(Elf32_Sym) ||
	    !in_file(elf_size, symtab->sh_offset, 1, symtab->sh_size))
		return MARS_ERROR_FORMAT;

	for (i = 0; i < ehdr->e_shnum; i++) {
		const Elf32_Shdr *rel = shdr_get(ehdr, i);
		const Elf32_Shdr *target;

		if (rel->sh_type != SHT_RELA && rel->sh_type != SHT_REL)
			continue;
		if (rel->sh_info >= ehdr->e_shnum)
			return MARS_ERROR_FORMAT;

		/* relocations of what is not loaded are of no concern */
		target = shdr_get(ehdr, rel->sh_info);
		if (!(target->sh_flags & SHF_ALLOC) || target->sh_type == SHT_NOBITS)
			continue;

		/* the SPU's are all with addends */
		if (rel->sh_type != SHT_RELA || rel->sh_entsize < sizeof(Elf32_Rela) ||
		    rel->sh_link >= ehdr->e_shnum || shdr_get(ehdr, rel->sh_link) != symtab ||
		    !in_file(elf_size, rel->sh_offset, 1, rel->sh_size))
			return MARS_ERROR_FORMAT;

		for (j = 0; j < rel->sh_size / rel->sh_entsize; j++) {
			const Elf32_Rela *rela = (const Elf32_Rela *)
				((const uint8_t *)ehdr + rel->sh_offset + j * rel->sh_entsize);
			uint32_t type = ELF32_R_TYPE(rela->r_info), sym = ELF32_R_SYM(rela->r_info);
			uint32_t shift, mask, lsb, value, field, linked, word;
			const Elf32_Sym *symbol;
			int is_signed, moves, absolute;

			moves = reloc_field(type, &shift, &mask, &lsb, &is_signed);
			if (moves < 0)
				return MARS_ERROR_FORMAT;
			if (type == R_SPU_NONE || type == R_SPU_ADD_PIC)
				continue;

			if (file_size < 4 || rela->r_offset > file_size - 4 || (rela->r_offset & 3) ||
			    sym >= symtab->sh_size / symtab->sh_entsize)
				return MARS_ERROR_FORMAT;

			symbol = (const Elf32_Sym *)((const uint8_t *)ehdr + symtab->sh_offset +
						     sym * symtab->sh_entsize);
			absolute = !sym || symbol->st_shndx == SHN_ABS || symbol->st_shndx == SHN_UNDEF;

			/* code moves with what it branches to, but not away from a fixed address */
			if (!moves) {
				if (absolute)
					return MARS_ERROR_FORMAT;
				continue;
			}

			/* undefined symbols are 0 when weak, else the link failed */
			if (sym && symbol->st_shndx == SHN_UNDEF &&
			    ELF32_ST_BIND(symbol->st_info) != STB_WEAK)
				return MARS_ERROR_FORMAT;

			value = symbol->st_value + rela->r_addend;

			/* what the link put there: a check that the relocation is read as it was made */
			memcpy(&word, image + rela->r_offset, 4);
			if (!reloc_encode(type, value, &linked) || (word & mask) != linked)
				return MARS_ERROR_FORMAT;

			/* addresses in the program move with it; absolute ones stay */
			if (!absolute)
				value += base;

			if (!reloc_encode(type, value, &field))
				return MARS_ERROR_FORMAT;
			word = (word & ~mask) | field;
			memcpy(image + rela->r_offset, &word, 4);
		}
	}

	return MARS_SUCCESS;
}

int mars_job_program_create_at(const void *elf_image, uint32_t elf_size, uint32_t ls_offset,
			       uint64_t *program_ea_ret)
{
	int ret, i, found = 0;
	uint32_t file_end = 0, mem_end = 0, text_end = ~0u, start = ~0u, image_size, bss_size;
	uint32_t base = MARS_JQ_LS_PROGRAM + ls_offset;
	uint64_t program_ea;
	uint8_t *image;
	struct mars_job_program *program;
	const Elf32_Ehdr *ehdr = (const Elf32_Ehdr *)elf_image;

	if (!elf_image || !program_ea_ret)
		return MARS_ERROR_NULL;
	if (ls_offset & (MARS_JQ_LS_ALIGN - 1))
		return MARS_ERROR_ALIGN;

	ret = elf_check(ehdr, elf_size);
	if (ret != MARS_SUCCESS)
		return ret;

	/* the image spans the loadable segments as linked, from LS address 0 */
	for (i = 0; i < ehdr->e_phnum; i++) {
		const Elf32_Phdr *phdr = phdr_get(ehdr, i);
		uint32_t offset;

		if (phdr->p_type != PT_LOAD || !phdr->p_memsz)
			continue;
		if (phdr->p_filesz > phdr->p_memsz ||
		    !in_file(elf_size, phdr->p_offset, 1, phdr->p_filesz))
			return MARS_ERROR_FORMAT;
		offset = phdr->p_vaddr;
		if (offset > MARS_JOB_PROGRAM_SIZE_MAX ||
		    phdr->p_memsz > MARS_JOB_PROGRAM_SIZE_MAX - offset)
			return MARS_ERROR_FORMAT;

		if (offset + phdr->p_filesz > file_end)
			file_end = offset + phdr->p_filesz;
		if (offset + phdr->p_memsz > mem_end)
			mem_end = offset + phdr->p_memsz;

		/* the text ends where the first segment the job may write begins */
		if ((phdr->p_flags & PF_W) && offset < text_end)
			text_end = offset;
		if (offset < start)
			start = offset;
		found = 1;
	}

	/* a program linked to run elsewhere, as before relocation came */
	if (!found || start || ehdr->e_entry >= file_end)
		return MARS_ERROR_FORMAT;

	image_size = (file_end + 15) & ~15;
	bss_size = mem_end > image_size ? ((mem_end - image_size + 15) & ~15) : 0;

	/* image and bss lie in the job's LS from ls_offset on */
	if (ls_offset > MARS_JOB_LS_MAX || image_size + bss_size > MARS_JOB_LS_MAX - ls_offset)
		return MARS_ERROR_LIMIT;

	program_ea = mars_ea_memalign(MARS_JOB_PROGRAM_ALIGN,
				      MARS_JOB_PROGRAM_HEADER_SIZE + image_size);
	if (!program_ea)
		return MARS_ERROR_MEMORY;

	program = mars_ea_to_ptr(program_ea);
	image = (uint8_t *)program + MARS_JOB_PROGRAM_HEADER_SIZE;

	/* gaps between segments and the rounding up are zero */
	memset(program, 0, MARS_JOB_PROGRAM_HEADER_SIZE + image_size);

	for (i = 0; i < ehdr->e_phnum; i++) {
		const Elf32_Phdr *phdr = phdr_get(ehdr, i);

		if (phdr->p_type == PT_LOAD && phdr->p_memsz && phdr->p_filesz)
			memcpy(image + phdr->p_vaddr, (const uint8_t *)ehdr + phdr->p_offset,
			       phdr->p_filesz);
	}

	/* the program runs where the modules load it */
	ret = relocate(ehdr, elf_size, image, file_end, base);
	if (ret != MARS_SUCCESS) {
		mars_ea_free(program_ea);
		return ret;
	}

	program->image_ea = program_ea + MARS_JOB_PROGRAM_HEADER_SIZE;
	program->image_size = image_size;
	program->text_size = text_end < image_size ? (text_end & ~15) : image_size;
	program->bss_size = bss_size;
	program->entry = base + ehdr->e_entry;
	program->base = base;
	program->stamp = mars_get_ticks();

	mars_ea_sync();

	*program_ea_ret = program_ea;

	return MARS_SUCCESS;
}

int mars_job_program_create(const void *elf_image, uint32_t elf_size, uint64_t *program_ea_ret)
{
	return mars_job_program_create_at(elf_image, elf_size, 0, program_ea_ret);
}

int mars_job_program_destroy(uint64_t program_ea)
{
	if (!program_ea)
		return MARS_ERROR_NULL;
	if (program_ea & (MARS_JOB_PROGRAM_ALIGN - 1))
		return MARS_ERROR_ALIGN;

	mars_ea_free(program_ea);

	return MARS_SUCCESS;
}
