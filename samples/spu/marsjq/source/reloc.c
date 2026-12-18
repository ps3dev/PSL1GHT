#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#include <lv2/systime.h>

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
			phdr->vaddr += 0x40000 - MARS_JOB_LS_MAX;
			phdr->paddr += 0x40000 - MARS_JOB_LS_MAX;
		}
	}
	ehdr->entry += 0x40000 - MARS_JOB_LS_MAX;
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

static void pass_or_fail_jobs(const char *what, uint32_t bad, uint32_t jobs)
{
	if (bad) {
		printf("  FAIL %s: %u of %u jobs wrong\n", what, bad, jobs);
		failures++;
	} else
		printf("  ok   %s: %u jobs\n", what, jobs);
}

/* the job's ELF with mark in job_mark, or NULL when it has no job_mark */
static uint8_t *elf_marked(uint32_t mark)
{
	uint8_t *elf = elf_copy();
	struct elf_ehdr *ehdr = (struct elf_ehdr *)elf;
	uint32_t i, k, p;

	for (i = 0; i < ehdr->shnum; i++) {
		const struct elf_shdr *sym = shdr(elf, i);
		const char *names = (const char *)elf + shdr(elf, sym->link)->offset;

		if (sym->type != ELF_SHT_SYMTAB)
			continue;
		for (k = 0; k < sym->size / 16; k++) {
			const uint32_t *entry = (const uint32_t *)(elf + sym->offset + k * 16);

			if (strcmp(names + entry[0], "job_mark"))
				continue;
			for (p = 0; p < ehdr->phnum; p++) {
				struct elf_phdr *phdr = (struct elf_phdr *)(elf + ehdr->phoff +
									   p * ehdr->phentsize);

				if (phdr->type == ELF_PT_LOAD && entry[1] >= phdr->vaddr &&
				    entry[1] + 4 <= phdr->vaddr + phdr->filesz) {
					*(uint32_t *)(elf + phdr->offset + entry[1] - phdr->vaddr) = mark;
					return elf;
				}
			}
		}
	}

	free(elf);
	return NULL;
}

/* the job's program with mark in job_mark, made at ls_offset; 0 when it could not be */
static uint64_t program_marked(uint32_t mark, uint32_t ls_offset)
{
	uint8_t *elf = elf_marked(mark);
	uint64_t made = 0;

	if (!elf || mars_job_program_create_at(elf, job_bin_size, ls_offset, &made) != MARS_SUCCESS) {
		printf("  FAIL no program with job_mark 0x%08x at 0x%x\n", mark, ls_offset);
		failures++;
		made = 0;
	}
	free(elf);
	return made;
}

/*
 * Runs jobs that check their addresses, job j of programs[j % count], on jq, then hold if given,
 * and lets go of the job holding the module once its jobs are queued if release is given. Checks
 * each
 * job read the mark of its own program, marks[j % count] in the upper 16 bits. Each job adds 1 to
 * the mark in its text: with held, a job finds the jobs of its program before it counted there,
 * as the module kept the text; without, it finds the mark as made, as the text was loaded
 * again. MARKS_ANY checks only the upper 16 bits. Prints what as passed or failed.
 */
#define HELD_JOBS		40

enum marks_count { MARKS_ANY, MARKS_LOADED, MARKS_HELD };

static void marks_run(const char *what, const struct mars_jq_id *jq, const struct jqtest_ro *ro,
		      const uint64_t *programs, const uint32_t *marks, uint32_t count,
		      enum marks_count counting, struct jqtest_job *hold, uint32_t *release)
{
	struct jqtest_job *jobs = jobs_alloc(HELD_JOBS);
	const struct mars_job *list[HELD_JOBS];
	uint32_t *in = words_alloc(HELD_JOBS), *out = words_alloc(HELD_JOBS), j, bad = 0;
	uint64_t fence;

	memset(in, 0, HELD_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	memset(out, 0, HELD_JOBS * JQTEST_WORDS * sizeof(uint32_t));

	CHECK(mars_jq_fence_create(&fence));
	for (j = 0; j < HELD_JOBS; j++) {
		struct jqtest_params *params;

		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, 0);
		jobs[j].header.program_ea = programs[j % count];
		params = MARS_JOB_USER_DATA(&jobs[j]);
		params->copy = JQTEST_RELOC;
		params->arg = j + 10;
		list[j] = (const struct mars_job *)&jobs[j];
	}
	/*
	 * All at once: submitted one by one, a job the module finished before the next came would
	 * leave it idle, and a busy-waiting module yields its SPU then, which it may come back to
	 * on another, holding nothing
	 */
	CHECK(mars_jq_submit_list(jq, list, HELD_JOBS, 0, fence, 0));
	/* queued before the jobs finish, so the module does not leave its SPU after them */
	if (hold)
		CHECK(mars_jq_submit(jq, (struct mars_job *)hold, 0, 0, 0));
	if (release)
		__atomic_store_n(&release[0], 1, __ATOMIC_SEQ_CST);
	CHECK(mars_jq_fence_wait(fence));
	mars_jq_fence_destroy(fence);

	for (j = 0; j < HELD_JOBS; j++) {
		const struct jqtest_reloc *report =
			(const struct jqtest_reloc *)(out + j * JQTEST_WORDS);

		uint32_t want = marks[j % count] + (counting == MARKS_HELD ? j / count : 0);

		if (counting == MARKS_ANY)
			want = (report->mark & 0xffff) | marks[j % count];
		if (!report->text_ok || !report->data_ok ||
		    report->calls != (j + 10) + 1 + (j + 10) * 2 || report->mark != want) {
			if (!bad)
				printf("  FAIL %s: job %u read mark 0x%08x, not 0x%08x (text %u, "
				       "data %u, calls %u, at 0x%x)\n", what, j, report->mark,
				       want, report->text_ok, report->data_ok, report->calls,
				       report->pc);
			bad++;
		}
	}
	pass_or_fail_jobs(what, bad, HELD_JOBS);

	free(out);
	free(in);
	free(jobs);
}

/*
 * Modules keep the text of programs loaded where they run. On one busy-waiting SPU, so each
 * module holds what the jobs before left, as long as it does not leave its SPU: a program is kept for its next job; a program made
 * where a destroyed one was is not taken for it; two programs side by side are both kept in a
 * program area, and only the last without one; programs that overlap overwrite each other; more
 * programs than a module holds run in turn.
 */
static void test_programs_held(const struct jqtest_ro *ro, uint64_t program_at)
{
	struct mars_jq_params params = { 0, 1, 0, 0, MARS_JQ_FLAG_BUSY_WAIT, AT_AREA };
	struct mars_jq_id jq;
	struct jqtest_job *hold = jobs_alloc(1);
	uint32_t *release = memalign(128, 128), *hold_in = words_alloc(1);
	uint64_t programs[5], first;
	uint32_t marks[5], k;

	/*
	 * The same job, made again where it was, holds another mark. A module that leaves its SPU
	 * may come back on another, where it holds nothing: a job of the program 4 KB in, which
	 * the job's does not overlap, keeps it on its SPU while one is destroyed and the other
	 * made.
	 */
	memset(hold_in, 0, JQTEST_WORDS * sizeof(uint32_t));
	memset(release, 0, 128);
	job_init(hold, hold_in, release, ro, 0);
	hold->header.program_ea = program_at;
	((struct jqtest_params *)MARS_JOB_USER_DATA(hold))->copy = JQTEST_HOLD;

	CHECK(mars_jq_create(mars, &jq, "held", &params));
	marks[0] = 0x11110000;
	programs[0] = program_marked(marks[0], 0);
	if (programs[0]) {
		marks_run("a program kept for its next jobs", &jq, ro, programs, marks, 1,
			  MARKS_HELD, hold, NULL);
		first = programs[0];
		mars_job_program_destroy(programs[0]);
		marks[0] = 0x22220000;
		programs[0] = program_marked(marks[0], 0);
		if (programs[0] == first)
			marks_run("a program made where one was", &jq, ro, programs, marks, 1,
				  MARKS_HELD, NULL, release);
		else
			printf("  ..   a program made where one was: made elsewhere, not checked\n");
		if (programs[0])
			mars_job_program_destroy(programs[0]);
	}
	__atomic_store_n(&release[0], 1, __ATOMIC_SEQ_CST);
	mars_jq_destroy(&jq);
	free(hold_in);
	free(release);
	free(hold);
	params.program_area = 0;

	/* 4 KB apart: both kept in an area of 8 KB, only the last without one */
	for (k = 0; k < 2; k++) {
		marks[k] = 0x33330000 + (k << 16);
		programs[k] = program_marked(marks[k], k * 0x1000);
	}
	if (programs[0] && programs[1]) {
		params.program_area = 0;
		CHECK(mars_jq_create(mars, &jq, "no area", &params));
		marks_run("two programs in turn, without an area only the last kept", &jq, ro,
			  programs, marks, 2, MARKS_LOADED, NULL, NULL);
		mars_jq_destroy(&jq);

		params.program_area = 0x2000;
		CHECK(mars_jq_create(mars, &jq, "area", &params));
		marks_run("two programs in turn, both kept in an area", &jq, ro, programs, marks, 2,
			  MARKS_HELD, NULL, NULL);
		mars_jq_destroy(&jq);
	}
	for (k = 0; k < 2; k++)
		if (programs[k])
			mars_job_program_destroy(programs[k]);

	/* 0x800 apart, each overlaps the other: neither holds once the other ran */
	params.program_area = 0x2000;
	CHECK(mars_jq_create(mars, &jq, "overlap", &params));
	for (k = 0; k < 2; k++) {
		marks[k] = 0xa0000000 + (k << 16);
		programs[k] = program_marked(marks[k], k * 0x800);
	}
	if (programs[0] && programs[1])
		marks_run("two programs that overlap, in turn", &jq, ro, programs, marks, 2,
			  MARKS_LOADED, NULL, NULL);
	for (k = 0; k < 2; k++)
		if (programs[k])
			mars_job_program_destroy(programs[k]);
	mars_jq_destroy(&jq);

	/* side by side, one more than a module holds */
	params.program_area = 0x5000;
	CHECK(mars_jq_create(mars, &jq, "five", &params));
	for (k = 0; k < 5; k++) {
		marks[k] = 0xb0000000 + (k << 16);
		programs[k] = program_marked(marks[k], k * 0x1000);
	}
	if (programs[0] && programs[1] && programs[2] && programs[3] && programs[4])
		marks_run("five programs side by side, in turn", &jq, ro, programs, marks, 5,
			  MARKS_ANY, NULL, NULL);
	for (k = 0; k < 5; k++)
		if (programs[k])
			mars_job_program_destroy(programs[k]);
	mars_jq_destroy(&jq);
}

/*
 * Jobs of two programs in turn on one SPU, computing, timed beside those of one program: without
 * a program area each loads its program; with one, both stay, and a job's inputs come while the
 * one before runs. All are queued behind a job that holds the SPU, so the module takes them
 * ahead and the time is the SPU's, not that of the submits.
 */
#define TURN_JOBS		1024

static void test_programs_in_turn(const struct jqtest_ro *ro, uint64_t program_at)
{
	static const struct {
		const char *name;
		uint32_t area;
		uint32_t two;
	} runs[] = {
		{ "one program", 0, 0 },
		{ "two programs in turn, no program area", 0, 1 },
		{ "two programs in turn, a program area", AT_AREA, 1 },
	};
	struct jqtest_job *jobs = jobs_alloc(TURN_JOBS), *hold = jobs_alloc(1);
	uint32_t *in = words_alloc(TURN_JOBS), *out = words_alloc(TURN_JOBS), j, k;
	uint32_t *release = memalign(128, 128);
	uint64_t fence, start, took;

	fill(in, TURN_JOBS, 0x300);
	CHECK(mars_jq_fence_create(&fence));
	for (k = 0; k < sizeof(runs) / sizeof(runs[0]); k++) {
		struct mars_jq_params params = { 2 * TURN_JOBS, 1, 0, 0, MARS_JQ_FLAG_NONE,
						 runs[k].area };
		struct mars_jq_id jq;

		memset(out, 0, TURN_JOBS * JQTEST_WORDS * sizeof(uint32_t));
		for (j = 0; j < TURN_JOBS; j++) {
			job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, 7 + j);
			jobs[j].header.program_ea = (runs[k].two && (j & 1)) ? program_at : program;
		}

		job_init(hold, in, release, ro, 0);
		((struct jqtest_params *)MARS_JOB_USER_DATA(hold))->copy = JQTEST_HOLD;
		memset(release, 0, 128);

		CHECK(mars_jq_create(mars, &jq, "in turn", &params));
		CHECK(mars_jq_submit(&jq, (struct mars_job *)hold, 0, 0, 0));
		for (j = 0; j < TURN_JOBS; j++)
			CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, 0));
		start = sysGetSystemTime();
		__atomic_store_n(&release[0], 1, __ATOMIC_SEQ_CST);
		CHECK(mars_jq_fence_wait(fence));
		took = sysGetSystemTime() - start;
		CHECK(mars_jq_destroy(&jq));

		printf("  ..   %s: %u jobs of 1 KB on 1 SPU in %llu us, %.2f us a job\n",
		       runs[k].name, TURN_JOBS, (unsigned long long)took,
		       (double)took / TURN_JOBS);
		verify(runs[k].name, in, out, TURN_JOBS, ro->scale, 7);
	}

	mars_jq_fence_destroy(fence);
	free(release);
	free(hold);
	free(out);
	free(in);
	free(jobs);
}

/*
 * Whether jobs of two programs in turn are prefetched, told by where their inputs lie: a job that
 * is not prefetched has the first in and out slot after its program, or after the area; one that
 * is, the slot after the job before it. Jobs queued behind one that holds the SPU, which differs
 * in size so the first is not prefetched behind it. Without a program area no job of another
 * program may be prefetched, as its slots lie elsewhere; with one, they are.
 */
#define SLOT_JOBS		16

static void test_prefetch_slots(const struct jqtest_ro *ro, uint64_t program_at)
{
	struct jqtest_job *jobs = jobs_alloc(SLOT_JOBS), *hold = jobs_alloc(1);
	uint32_t *in = words_alloc(SLOT_JOBS), *out = words_alloc(SLOT_JOBS), j, k;
	uint32_t *release = memalign(128, 128);
	uint64_t fence;

	memset(in, 0, SLOT_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	CHECK(mars_jq_fence_create(&fence));
	for (k = 0; k < 2; k++) {
		struct mars_jq_params params = { 64, 1, 0, 0, MARS_JQ_FLAG_NONE, k ? AT_AREA : 0 };
		struct mars_jq_id jq;
		uint32_t first[2] = { 0, 0 }, other = 0, low = ~0u;

		memset(out, 0, SLOT_JOBS * JQTEST_WORDS * sizeof(uint32_t));
		for (j = 0; j < SLOT_JOBS; j++) {
			struct jqtest_params *p;

			job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, 0);
			jobs[j].header.program_ea = (j & 1) ? program_at : program;
			p = MARS_JOB_USER_DATA(&jobs[j]);
			p->copy = JQTEST_RELOC;
			p->arg = j + 10;
		}
		job_init(hold, in, release, ro, 0);
		hold->header.out_size = 128;
		((struct jqtest_params *)MARS_JOB_USER_DATA(hold))->copy = JQTEST_HOLD;
		memset(release, 0, 128);

		CHECK(mars_jq_create(mars, &jq, "slots", &params));
		CHECK(mars_jq_submit(&jq, (struct mars_job *)hold, 0, 0, 0));
		for (j = 0; j < SLOT_JOBS; j++)
			CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, 0));
		__atomic_store_n(&release[0], 1, __ATOMIC_SEQ_CST);
		CHECK(mars_jq_fence_wait(fence));
		CHECK(mars_jq_destroy(&jq));

		/* jobs not in the first slot of their program, or of the area */
		for (j = 0; j < SLOT_JOBS; j++) {
			const struct jqtest_reloc *report =
				(const struct jqtest_reloc *)(out + j * JQTEST_WORDS);
			uint32_t slot0 = k ? LS_START + AT_AREA : first[j & 1];

			if (!k && !first[j & 1])
				slot0 = first[j & 1] = report->in;
			if (report->in != slot0)
				other++;
			if (report->in < low)
				low = report->in;
		}

		if (!k) {
			if (other) {
				printf("  FAIL without an area, %u of %u jobs of two programs in turn "
				       "were prefetched\n", other, SLOT_JOBS);
				failures++;
			} else
				printf("  ok   without an area, no job of another program was "
				       "prefetched: %u jobs\n", SLOT_JOBS);
		} else if (low < LS_START + AT_AREA || !other) {
			printf("  FAIL in an area, %u of %u jobs of two programs in turn were "
			       "prefetched, inputs from 0x%x\n", other, SLOT_JOBS, low);
			failures++;
		} else
			printf("  ok   in an area, jobs of two programs in turn were prefetched: "
			       "%u of %u\n", other, SLOT_JOBS);
	}

	mars_jq_fence_destroy(fence);
	free(release);
	free(hold);
	free(out);
	free(in);
	free(jobs);
}

void test_reloc(struct jqtest_ro *ro)
{
	uint64_t program_at;

	/* not 0: the jobs of two programs in turn are checked to have computed on their own inputs */
	ro->scale = 59;

	test_refused_programs();
	test_relocated(ro);

	expect_program_at("refuses an offset not a multiple of 128", AT_OFFSET + 16, MARS_ERROR_ALIGN);
	expect_program_at("refuses a program past the job's LS", MARS_JOB_LS_MAX, MARS_ERROR_LIMIT);
	expect_program_at("refuses an offset past the end of LS", 0xffffff80, MARS_ERROR_LIMIT);

	CHECK(mars_job_program_create_at(job_bin, job_bin_size, AT_OFFSET, &program_at));
	test_program_at(ro, program_at);
	test_program_area(ro, program_at);
	test_prefetch_slots(ro, program_at);
	test_programs_in_turn(ro, program_at);
	test_programs_held(ro, program_at);
	mars_job_program_destroy(program_at);
}
