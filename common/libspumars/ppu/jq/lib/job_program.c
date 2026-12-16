#include <string.h>

#include <mars/base.h>
#include <mars/error.h>

#include "mars/jq.h"

#include "elf.h"
#include "jq_internal_types.h"

#define MARS_JOB_EM_SPU				23

/* LS a job's image and bss may take: what is left after the kernel, module and buffers */
#define MARS_JOB_PROGRAM_SIZE_MAX	(128 * 1024)

static int elf_check(const Elf32_Ehdr *ehdr)
{
	if (memcmp(ehdr->e_ident, "\177ELF", 4) ||
	    ehdr->e_ident[EI_CLASS] != ELFCLASS32)
		return MARS_ERROR_FORMAT;
	if (ehdr->e_machine != MARS_JOB_EM_SPU)
		return MARS_ERROR_FORMAT;
	if (ehdr->e_type != ET_EXEC && ehdr->e_type != ET_DYN)
		return MARS_ERROR_FORMAT;
	if (!ehdr->e_phnum || ehdr->e_phentsize < sizeof(Elf32_Phdr))
		return MARS_ERROR_FORMAT;

	return MARS_SUCCESS;
}

static const Elf32_Phdr *phdr_get(const Elf32_Ehdr *ehdr, int i)
{
	return (const Elf32_Phdr *)((const uint8_t *)ehdr + ehdr->e_phoff + i * ehdr->e_phentsize);
}

int mars_job_program_create(const void *elf_image, uint64_t *program_ea_ret)
{
	int ret, i, found = 0;
	uint32_t file_end = 0, mem_end = 0, image_size, bss_size;
	uint64_t program_ea;
	uint8_t *image;
	struct mars_job_program *program;
	const Elf32_Ehdr *ehdr = (const Elf32_Ehdr *)elf_image;

	if (!elf_image || !program_ea_ret)
		return MARS_ERROR_NULL;

	ret = elf_check(ehdr);
	if (ret != MARS_SUCCESS)
		return ret;

	/* the image spans the loadable segments as linked, from LS address 0 */
	for (i = 0; i < ehdr->e_phnum; i++) {
		const Elf32_Phdr *phdr = phdr_get(ehdr, i);

		if (phdr->p_type != PT_LOAD)
			continue;
		if (phdr->p_filesz > phdr->p_memsz)
			return MARS_ERROR_FORMAT;
		if (phdr->p_vaddr > MARS_JOB_PROGRAM_SIZE_MAX ||
		    phdr->p_memsz > MARS_JOB_PROGRAM_SIZE_MAX - phdr->p_vaddr)
			return MARS_ERROR_FORMAT;

		if (phdr->p_vaddr + phdr->p_filesz > file_end)
			file_end = phdr->p_vaddr + phdr->p_filesz;
		if (phdr->p_vaddr + phdr->p_memsz > mem_end)
			mem_end = phdr->p_vaddr + phdr->p_memsz;
		found = 1;
	}

	if (!found || ehdr->e_entry >= file_end)
		return MARS_ERROR_FORMAT;

	image_size = (file_end + 15) & ~15;
	bss_size = mem_end > image_size ? ((mem_end - image_size + 15) & ~15) : 0;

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

		if (phdr->p_type == PT_LOAD && phdr->p_filesz)
			memcpy(image + phdr->p_vaddr, (const uint8_t *)ehdr + phdr->p_offset,
			       phdr->p_filesz);
	}

	program->image_ea = program_ea + MARS_JOB_PROGRAM_HEADER_SIZE;
	program->image_size = image_size;
	program->bss_size = bss_size;
	program->entry = ehdr->e_entry;

	mars_ea_sync();

	*program_ea_ret = program_ea;

	return MARS_SUCCESS;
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
