#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#include <mars/context.h>
#include <mars/error.h>
#include <mars/jq.h>

#include "sample.h"
#include "job_bin.h"

/* the ELF of a job program, as the tests change it */
#define ELF_PT_LOAD		1
#define ELF_SHT_SYMTAB	2
#define ELF_SHT_RELA	4
#define ELF_SHF_ALLOC	2
#define R_SPU_ADDR18	5
#define R_SPU_ADDR32	6
#define R_SPU_PPU32		15

struct elf_ehdr {
	uint8_t ident[16];
	uint16_t type, machine;
	uint32_t version, entry, phoff, shoff, flags;
	uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
};

struct elf_phdr {
	uint32_t type, offset, vaddr, paddr, filesz, memsz, flags, align;
};

struct elf_shdr {
	uint32_t name, type, flags, addr, offset, size, link, info, addralign, entsize;
};

struct elf_rela {
	uint32_t offset, info;
	int32_t addend;
};

static uint8_t *elf_copy(void)
{
	uint8_t *elf = memalign(128, job_bin_size);

	memcpy(elf, job_bin, job_bin_size);

	return elf;
}

static struct elf_shdr *shdr(uint8_t *elf, uint32_t i)
{
	struct elf_ehdr *ehdr = (struct elf_ehdr *)elf;

	return (struct elf_shdr *)(elf + ehdr->shoff + i * ehdr->shentsize);
}

/* the first relocation of loaded code or data, of type if not 0 */
static struct elf_rela *rela_find(uint8_t *elf, uint32_t type)
{
	struct elf_ehdr *ehdr = (struct elf_ehdr *)elf;
	uint32_t i, j;

	for (i = 0; i < ehdr->shnum; i++) {
		struct elf_shdr *rel = shdr(elf, i);

		if (rel->type != ELF_SHT_RELA || !(shdr(elf, rel->info)->flags & ELF_SHF_ALLOC))
			continue;
		for (j = 0; j < rel->size / sizeof(struct elf_rela); j++) {
			struct elf_rela *rela = (struct elf_rela *)(elf + rel->offset) + j;

			if (!type || (rela->info & 0xff) == type)
				return rela;
		}
	}

	return 0;
}

/* what mars_job_program_create returns for the program as changed, of size bytes */
static void expect_program_size(const char *what, uint8_t *elf, uint32_t size, int want)
{
	uint64_t made = 0;
	int ret = mars_job_program_create(elf, size, &made);

	expect(what, ret, want);
	if (ret == MARS_SUCCESS)
		mars_job_program_destroy(made);
}

static void expect_program(const char *what, uint8_t *elf, int want)
{
	expect_program_size(what, elf, job_bin_size, want);
}

/* programs mars_job_program_create cannot relocate */
static void test_refused_programs(void)
{
	struct elf_ehdr *ehdr;
	struct elf_rela *rela;
	uint8_t *elf;
	uint32_t i;

	/* cut short in the middle of each part that is read: refused before anything past it is */
	elf = elf_copy();
	ehdr = (struct elf_ehdr *)elf;
	expect_program_size("refuses a program whose section headers are cut short", elf,
			    ehdr->shoff + ehdr->shnum * ehdr->shentsize - 4, MARS_ERROR_FORMAT);
	for (i = 0; i < ehdr->shnum; i++) {
		if (shdr(elf, i)->type == ELF_SHT_SYMTAB)
			expect_program_size("refuses a program whose symbols are cut short", elf,
					    shdr(elf, i)->offset + shdr(elf, i)->size - 4,
					    MARS_ERROR_FORMAT);
	}
	for (i = 0; i < ehdr->phnum; i++) {
		struct elf_phdr *phdr = (struct elf_phdr *)(elf + ehdr->phoff + i * ehdr->phentsize);

		if (phdr->type == ELF_PT_LOAD && phdr->filesz) {
			expect_program_size("refuses a program whose segments are cut short", elf,
					    phdr->offset + phdr->filesz - 4, MARS_ERROR_FORMAT);
			break;
		}
	}
	expect_program_size("refuses a program of its ELF header only", elf, 52, MARS_ERROR_FORMAT);
	expect_program_size("refuses a program shorter than an ELF header", elf, 16,
			    MARS_ERROR_FORMAT);
	expect_program("makes the program from all of it", elf, MARS_SUCCESS);
	free(elf);

	/* the old way: linked to run from where the modules load it */
	elf = elf_copy();
	ehdr = (struct elf_ehdr *)elf;
	for (i = 0; i < ehdr->phnum; i++) {
		struct elf_phdr *phdr = (struct elf_phdr *)(elf + ehdr->phoff + i * ehdr->phentsize);

		if (phdr->type == ELF_PT_LOAD) {
			phdr->vaddr += 0x5a00;
			phdr->paddr += 0x5a00;
		}
	}
	ehdr->entry += 0x5a00;
	expect_program("refuses a program not linked from 0", elf, MARS_ERROR_FORMAT);
	free(elf);

	/* stripped: its relocations are gone with its symbols */
	elf = elf_copy();
	ehdr = (struct elf_ehdr *)elf;
	for (i = 0; i < ehdr->shnum; i++) {
		if (shdr(elf, i)->type == ELF_SHT_SYMTAB)
			shdr(elf, i)->type = 0;
	}
	expect_program("refuses a program without symbols", elf, MARS_ERROR_FORMAT);
	free(elf);

	elf = elf_copy();
	rela = rela_find(elf, 0);
	if (rela) {
		rela->info = (rela->info & ~0xff) | R_SPU_PPU32;
		expect_program("refuses an address in main memory", elf, MARS_ERROR_FORMAT);
	} else {
		printf("  FAIL the job has no relocations\n");
		failures++;
	}
	free(elf);

	/* the relocation is not what the link made: read wrong, it would move the wrong thing */
	elf = elf_copy();
	rela = rela_find(elf, R_SPU_ADDR18);
	if (!rela)
		rela = rela_find(elf, R_SPU_ADDR32);
	if (rela) {
		rela->addend += 16;
		expect_program("refuses a relocation that does not match its program", elf,
			       MARS_ERROR_FORMAT);
	} else {
		printf("  FAIL the job has no absolute relocations\n");
		failures++;
	}
	free(elf);
}

/*
 * Jobs whose text and data hold addresses: right only once relocated. More jobs than SPUs, so
 * modules run them with the text kept from the job before, and of two programs in turn.
 */
static void test_relocated(const struct jqtest_ro *ro)
{
	struct mars_jq_id jq;
	struct jqtest_job *jobs = jobs_alloc(NUM_JOBS);
	uint32_t *in = words_alloc(NUM_JOBS), *out = words_alloc(NUM_JOBS), j, bad = 0;
	uint32_t pc_low = ~0u, pc_high = 0;
	uint64_t fence;

	memset(in, 0, NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	memset(out, 0, NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t));

	CHECK(mars_jq_create(mars, &jq, "reloc", NULL));
	CHECK(mars_jq_fence_create(&fence));
	for (j = 0; j < NUM_JOBS; j++) {
		struct jqtest_params *params;

		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, 0);
		jobs[j].header.program_ea = (j & 4) ? program2 : program;
		params = MARS_JOB_USER_DATA(&jobs[j]);
		params->copy = JQTEST_RELOC;
		params->arg = j + 10;
		CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, 0));
	}
	CHECK(mars_jq_fence_wait(fence));

	for (j = 0; j < NUM_JOBS; j++) {
		const struct jqtest_reloc *report =
			(const struct jqtest_reloc *)(out + j * JQTEST_WORDS);

		if (!report->text_ok || !report->data_ok ||
		    report->calls != (j + 10) + 1 + (j + 10) * 2) {
			if (!bad)
				printf("  FAIL job %u: text %u, data %u, calls %u, at 0x%x\n", j,
				       report->text_ok, report->data_ok, report->calls, report->pc);
			bad++;
		}
		if (report->pc < pc_low)
			pc_low = report->pc;
		if (report->pc > pc_high)
			pc_high = report->pc;
	}
	if (bad) {
		printf("  FAIL relocated addresses in text and data: %u of %u jobs wrong\n", bad,
		       NUM_JOBS);
		failures++;
	} else if (pc_low < 0x40000 - MARS_JOB_LS_MAX || pc_high != pc_low) {
		printf("  FAIL relocated jobs ran at 0x%x to 0x%x\n", pc_low, pc_high);
		failures++;
	} else
		printf("  ok   relocated addresses in text and data: %u jobs\n", NUM_JOBS);

	mars_jq_destroy(&jq);
	mars_jq_fence_destroy(fence);
	free(out);
	free(in);
	free(jobs);
}

/* what mars_job_program_create_at returns for the job's program at ls_offset */
static void expect_program_at(const char *what, uint32_t ls_offset, int want)
{
	uint64_t made = 0;
	int ret = mars_job_program_create_at(job_bin, job_bin_size, ls_offset, &made);

	expect(what, ret, want);
	if (ret == MARS_SUCCESS)
		mars_job_program_destroy(made);
}

/*
 * A program made 4 KB into the job's LS runs there: the same jobs, of it and of the program at
 * 0 in turn, run 4 KB higher. A job that fits with its program at 0 does not with it 4 KB in.
 */
#define AT_OFFSET		0x1000
#define AT_JOBS			16

static void test_program_at(const struct jqtest_ro *ro)
{
	struct mars_jq_id jq;
	struct jqtest_job *jobs = jobs_alloc(AT_JOBS);
	uint32_t *in = words_alloc(AT_JOBS), *out = words_alloc(AT_JOBS), j, bad = 0;
	uint32_t pc[2] = { 0, 0 }, pc_bad = 0;
	uint64_t fence, program_at;

	expect_program_at("refuses an offset not a multiple of 128", AT_OFFSET + 16, MARS_ERROR_ALIGN);
	expect_program_at("refuses a program past the job's LS", MARS_JOB_LS_MAX, MARS_ERROR_LIMIT);
	expect_program_at("refuses an offset past the end of LS", 0xffffff80, MARS_ERROR_LIMIT);

	CHECK(mars_job_program_create_at(job_bin, job_bin_size, AT_OFFSET, &program_at));

	memset(in, 0, AT_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	memset(out, 0, AT_JOBS * JQTEST_WORDS * sizeof(uint32_t));

	CHECK(mars_jq_create(mars, &jq, "program at", NULL));
	CHECK(mars_jq_fence_create(&fence));
	for (j = 0; j < AT_JOBS; j++) {
		struct jqtest_params *params;

		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, 0);
		jobs[j].header.program_ea = (j & 4) ? program_at : program;
		params = MARS_JOB_USER_DATA(&jobs[j]);
		params->copy = JQTEST_RELOC;
		params->arg = j + 10;
		CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, 0));
	}
	CHECK(mars_jq_fence_wait(fence));

	for (j = 0; j < AT_JOBS; j++) {
		const struct jqtest_reloc *report =
			(const struct jqtest_reloc *)(out + j * JQTEST_WORDS);
		uint32_t at = (j & 4) ? 1 : 0;

		if (!report->text_ok || !report->data_ok ||
		    report->calls != (j + 10) + 1 + (j + 10) * 2) {
			if (!bad)
				printf("  FAIL job %u: text %u, data %u, calls %u, at 0x%x\n", j,
				       report->text_ok, report->data_ok, report->calls, report->pc);
			bad++;
		}
		if (!pc[at])
			pc[at] = report->pc;
		else if (pc[at] != report->pc)
			pc_bad++;
	}
	if (bad) {
		printf("  FAIL a program 4 KB in: %u of %u jobs wrong\n", bad, AT_JOBS);
		failures++;
	} else if (pc_bad || pc[1] != pc[0] + AT_OFFSET) {
		printf("  FAIL a program 4 KB in ran at 0x%x, the one at 0 at 0x%x\n", pc[1], pc[0]);
		failures++;
	} else
		printf("  ok   a program 4 KB in ran 4 KB higher: %u jobs\n", AT_JOBS);

	/* LS less the default stack, in and out, ro and 4 KB: the program at 0 takes at most 4 KB */
	job_init(&jobs[0], in, out, ro, 0);
	jobs[0].header.program_ea = program_at;
	jobs[0].header.scratch_size = MARS_JOB_LS_MAX - AT_OFFSET - MARS_JOB_STACK_SIZE_DEFAULT -
				      2 * JQTEST_WORDS * sizeof(uint32_t) - 128;
	expect("refuses a job that fits only with its program at 0",
	       mars_jq_submit(&jq, (struct mars_job *)&jobs[0], 0, 0, 0), MARS_ERROR_LIMIT);

	mars_jq_destroy(&jq);
	mars_jq_fence_destroy(fence);
	mars_job_program_destroy(program_at);
	free(out);
	free(in);
	free(jobs);
}

void test_reloc(const struct jqtest_ro *ro)
{
	test_refused_programs();
	test_relocated(ro);
	test_program_at(ro);
}
