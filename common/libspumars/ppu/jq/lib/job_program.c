#include <string.h>

#include <mars/base.h>
#include <mars/error.h>

#include "mars/jq.h"

#include "elf.h"
#include "jq_internal_types.h"

#define MARS_JOB_EM_SPU				23

/* LS a job's image and bss may take at most; submit checks it with the job's buffers */
#define MARS_JOB_PROGRAM_SIZE_MAX	MARS_JQ_LS_JOB_MAX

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
	uint32_t file_end = 0, mem_end = 0, text_end = ~0u, image_size, bss_size;
	uint64_t program_ea;
	uint8_t *image;
	struct mars_job_program *program;
	const Elf32_Ehdr *ehdr = (const Elf32_Ehdr *)elf_image;

	if (!elf_image || !program_ea_ret)
		return MARS_ERROR_NULL;

	ret = elf_check(ehdr);
	if (ret != MARS_SUCCESS)
		return ret;

	/* the image spans the loadable segments as linked, from MARS_JOB_BASE_ADDR */
	for (i = 0; i < ehdr->e_phnum; i++) {
		const Elf32_Phdr *phdr = phdr_get(ehdr, i);
		uint32_t offset;

		if (phdr->p_type != PT_LOAD || !phdr->p_memsz)
			continue;
		if (phdr->p_filesz > phdr->p_memsz)
			return MARS_ERROR_FORMAT;
		if (phdr->p_vaddr < MARS_JOB_BASE_ADDR)
			return MARS_ERROR_FORMAT;

		offset = phdr->p_vaddr - MARS_JOB_BASE_ADDR;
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
		found = 1;
	}

	if (!found || ehdr->e_entry < MARS_JOB_BASE_ADDR ||
	    ehdr->e_entry - MARS_JOB_BASE_ADDR >= file_end)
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

		if (phdr->p_type == PT_LOAD && phdr->p_memsz && phdr->p_filesz)
			memcpy(image + phdr->p_vaddr - MARS_JOB_BASE_ADDR,
			       (const uint8_t *)ehdr + phdr->p_offset, phdr->p_filesz);
	}

	program->image_ea = program_ea + MARS_JOB_PROGRAM_HEADER_SIZE;
	program->image_size = image_size;
	program->text_size = text_end < image_size ? (text_end & ~15) : image_size;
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
