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

/* what mars_jq_create returns for a queue with a program area of area bytes */
static void expect_area(const char *what, uint32_t area, int want)
{
	struct mars_jq_params params = { 0, 1, 0, 0, MARS_JQ_FLAG_NONE, area };
	struct mars_jq_id jq;
	int ret = mars_jq_create(mars, &jq, "area", &params);

	expect(what, ret, want);
	if (ret == MARS_SUCCESS)
		mars_jq_destroy(&jq);
}

#define AT_OFFSET		0x1000
#define AT_AREA			0x2000
#define AT_JOBS			16
#define LS_START		(0x40000 - MARS_JOB_LS_MAX)

/* where the jobs of each of two programs ran, and the lowest input of each */
struct at_run {
	uint32_t pc[2];
	uint32_t in_low[2];
	uint32_t bad;		/* jobs whose addresses were wrong */
	uint32_t pc_bad;	/* jobs that ran elsewhere than others of their program */
};

/*
 * Runs AT_JOBS jobs that check their addresses on jq, of program and program_at by turns of 4.
 * Returns 0 when the run itself failed.
 */
static int at_run(const struct mars_jq_id *jq, const struct jqtest_ro *ro, uint64_t program_at,
		  struct at_run *run)
{
	struct jqtest_job *jobs = jobs_alloc(AT_JOBS);
	uint32_t *in = words_alloc(AT_JOBS), *out = words_alloc(AT_JOBS), j;
	uint64_t fence;
	int ok = 0;

	memset(run, 0, sizeof(*run));
	run->in_low[0] = run->in_low[1] = ~0u;
	memset(in, 0, AT_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	memset(out, 0, AT_JOBS * JQTEST_WORDS * sizeof(uint32_t));

	if (mars_jq_fence_create(&fence) != MARS_SUCCESS)
		goto out;
	for (j = 0; j < AT_JOBS; j++) {
		struct jqtest_params *params;

		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, 0);
		jobs[j].header.program_ea = (j & 4) ? program_at : program;
		params = MARS_JOB_USER_DATA(&jobs[j]);
		params->copy = JQTEST_RELOC;
		params->arg = j + 10;
		if (mars_jq_submit(jq, (struct mars_job *)&jobs[j], 0, fence, 0) != MARS_SUCCESS)
			goto fence;
	}
	if (mars_jq_fence_wait(fence) != MARS_SUCCESS)
		goto fence;

	for (j = 0; j < AT_JOBS; j++) {
		const struct jqtest_reloc *report =
			(const struct jqtest_reloc *)(out + j * JQTEST_WORDS);
		uint32_t at = (j & 4) ? 1 : 0;

		if (!report->text_ok || !report->data_ok ||
		    report->calls != (j + 10) + 1 + (j + 10) * 2) {
			if (!run->bad)
				printf("  FAIL job %u: text %u, data %u, calls %u, at 0x%x\n", j,
				       report->text_ok, report->data_ok, report->calls, report->pc);
			run->bad++;
		}
		if (!run->pc[at])
			run->pc[at] = report->pc;
		else if (run->pc[at] != report->pc)
			run->pc_bad++;
		if (report->in < run->in_low[at])
			run->in_low[at] = report->in;
	}
	ok = 1;

fence:
	mars_jq_fence_destroy(fence);
out:
	if (!ok) {
		printf("  FAIL jobs of two programs did not run\n");
		failures++;
	}
	free(out);
	free(in);
	free(jobs);
	return ok;
}

/*
 * A program made 4 KB into the job's LS runs there: the same jobs, of it and of the program at
 * 0 in turn, run 4 KB higher. A job that fits with its program at 0 does not with it 4 KB in.
 */
static void test_program_at(const struct jqtest_ro *ro, uint64_t program_at)
{
	struct mars_jq_id jq;
	struct jqtest_job *job = jobs_alloc(1);
	uint32_t *words = words_alloc(1);
	struct at_run run;

	CHECK(mars_jq_create(mars, &jq, "program at", NULL));
	if (at_run(&jq, ro, program_at, &run)) {
		if (run.bad) {
			printf("  FAIL a program 4 KB in: %u of %u jobs wrong\n", run.bad, AT_JOBS);
			failures++;
		} else if (run.pc_bad || run.pc[1] != run.pc[0] + AT_OFFSET) {
			printf("  FAIL a program 4 KB in ran at 0x%x, the one at 0 at 0x%x\n",
			       run.pc[1], run.pc[0]);
			failures++;
		} else
			printf("  ok   a program 4 KB in ran 4 KB higher: %u jobs\n", AT_JOBS);
	}

	/* LS less the default stack, in and out, ro and 4 KB: the program at 0 takes at most 4 KB */
	job_init(job, words, words, ro, 0);
	job->header.program_ea = program_at;
	job->header.scratch_size = MARS_JOB_LS_MAX - AT_OFFSET - MARS_JOB_STACK_SIZE_DEFAULT -
				   2 * JQTEST_WORDS * sizeof(uint32_t) - 128;
	expect("refuses a job that fits only with its program at 0",
	       mars_jq_submit(&jq, (struct mars_job *)job, 0, 0, 0), MARS_ERROR_LIMIT);

	mars_jq_destroy(&jq);
	free(words);
	free(job);
}

/*
 * In a queue with a program area of 8 KB, programs at 0 and 4 KB in run, and every job's
 * buffers start after the area whatever its program. A program past a 4 KB area is refused, as
 * is a job that fits only without the area.
 */
static void test_program_area(const struct jqtest_ro *ro, uint64_t program_at)
{
	struct mars_jq_params params = { 0, 1, 0, 0, MARS_JQ_FLAG_NONE, AT_AREA };
	struct mars_jq_id jq;
	struct jqtest_job *job = jobs_alloc(1);
	uint32_t *words = words_alloc(1);
	struct at_run run;

	expect_area("refuses a program area not a multiple of 128", AT_AREA + 16, MARS_ERROR_PARAMS);
	expect_area("refuses a program area larger than a job's LS", MARS_JOB_LS_MAX + 128,
		    MARS_ERROR_PARAMS);

	CHECK(mars_jq_create(mars, &jq, "program area", &params));
	if (at_run(&jq, ro, program_at, &run)) {
		if (run.bad || run.pc_bad || run.pc[1] != run.pc[0] + AT_OFFSET) {
			printf("  FAIL programs in an area: %u jobs wrong, ran at 0x%x and 0x%x\n",
			       run.bad, run.pc[0], run.pc[1]);
			failures++;
		} else if (run.in_low[0] != LS_START + AT_AREA ||
			   run.in_low[1] != LS_START + AT_AREA) {
			printf("  FAIL buffers after an area ending at 0x%x began at 0x%x and 0x%x\n",
			       LS_START + AT_AREA, run.in_low[0], run.in_low[1]);
			failures++;
		} else
			printf("  ok   two programs in a program area, buffers after it: %u jobs\n",
			       AT_JOBS);
	}

	/* fits after the program at 0, which takes at most 4 KB, but not after 8 KB of area */
	job_init(job, words, words, ro, 0);
	job->header.scratch_size = MARS_JOB_LS_MAX - AT_OFFSET - MARS_JOB_STACK_SIZE_DEFAULT -
				   2 * JQTEST_WORDS * sizeof(uint32_t) - 128;
	expect("refuses a job that fits only without the program area",
	       mars_jq_submit(&jq, (struct mars_job *)job, 0, 0, 0), MARS_ERROR_LIMIT);
	mars_jq_destroy(&jq);

	/* the program 4 KB in ends past an area of 4 KB */
	params.program_area = AT_OFFSET;
	CHECK(mars_jq_create(mars, &jq, "small area", &params));
	job_init(job, words, words, ro, 0);
	job->header.program_ea = program_at;
	expect("refuses a program past the queue's program area",
	       mars_jq_submit(&jq, (struct mars_job *)job, 0, 0, 0), MARS_ERROR_LIMIT);
	mars_jq_destroy(&jq);

	free(words);
	free(job);
}

void test_reloc(const struct jqtest_ro *ro)
{
	uint64_t program_at;

	test_refused_programs();
	test_relocated(ro);

	expect_program_at("refuses an offset not a multiple of 128", AT_OFFSET + 16, MARS_ERROR_ALIGN);
	expect_program_at("refuses a program past the job's LS", MARS_JOB_LS_MAX, MARS_ERROR_LIMIT);
	expect_program_at("refuses an offset past the end of LS", 0xffffff80, MARS_ERROR_LIMIT);

	CHECK(mars_job_program_create_at(job_bin, job_bin_size, AT_OFFSET, &program_at));
	test_program_at(ro, program_at);
	test_program_area(ro, program_at);
	mars_job_program_destroy(program_at);
}
