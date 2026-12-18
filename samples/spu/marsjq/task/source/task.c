#include <string.h>
#include <spu_mfcio.h>

#include <mars/task.h>
#include <mars/task_jq.h>

#include "jqtest.h"

/*
 * The sample's MARS task: submits jobs to a job queue from an SPU, built in its own local
 * storage as the host builds them, as its plan says.
 */

#define TAG				0

/* the sample's descriptors, 256 bytes, with room for one of 512 that is refused */
MARS_JOB_TYPE(jqtest_job, 256);
MARS_JOB_TYPE(jqtest_job_large, MARS_JOB_SIZE_MAX);

static struct jqtest_task_plan plan __attribute__((aligned(128)));
static struct jqtest_job_large job __attribute__((aligned(128)));

/* job number j of the plan, as job_init() makes it on the host */
static void job_build(uint32_t j)
{
	uint32_t bytes = JQTEST_WORDS * sizeof(uint32_t);
	uint64_t in = plan.in_ea + (uint64_t)j * bytes;
	struct jqtest_params *params;

	memset(&job, 0, sizeof(struct jqtest_job));
	job.header.program_ea = plan.program_ea;
	job.header.size = sizeof(struct jqtest_job);
	job.header.dma_ea_high = (uint32_t)(in >> 32);
	job.header.num_in = 1;
	job.header.num_ro = 1;
	job.header.in_size = bytes;
	job.header.out_size = bytes;

	mars_job_dma_set(&MARS_JOB_DMA(&job)[0], bytes, in);
	mars_job_dma_set(&MARS_JOB_DMA(&job)[1], sizeof(struct jqtest_ro), plan.ro_ea);

	params = MARS_JOB_USER_DATA(&job);
	params->out_ea = plan.out_ea + (uint64_t)j * bytes;
	params->add = j;
	params->copy = JQTEST_COMPUTE;
	params->passes = 1;
}

static int submit(uint64_t jq_ea, uint8_t group, uint32_t flags)
{
	struct mars_jq_id id = { plan.mars_context_ea, jq_ea };

	return mars_task_jq_submit(&id, (const struct mars_job *)&job, group, plan.fence_ea,
				   flags);
}

static void run(void)
{
	uint32_t j;
	int ret;

	for (j = plan.first; j < plan.first + plan.jobs; j++) {
		job_build(j);
		ret = submit(plan.jq_ea, plan.group, plan.flags);
		if (ret == MARS_SUCCESS)
			plan.submitted++;
		else if (ret == MARS_ERROR_BUSY)
			plan.busy++;
		else if (!plan.ret)
			plan.ret = ret;
	}
}

static void refused(void)
{
	job_build(0);
	plan.codes[0] = submit(plan.jq_ea, MARS_JQ_GROUPS, 0);

	job.header.size = 0;
	plan.codes[1] = submit(plan.jq_ea, 0, 0);

	/* valid, but larger than the queue's copies */
	job_build(0);
	job.header.size = sizeof(job);
	plan.codes[2] = submit(plan.jq_ea, 0, 0);

	job_build(0);
	plan.codes[3] = submit(plan.nocopy_jq_ea, 0, 0);
}

int mars_task_main(const struct mars_task_args *args)
{
	uint64_t plan_ea = args->type.u64[0];

	mfc_get(&plan, plan_ea, sizeof(plan), TAG, 0, 0);
	mfc_write_tag_mask(1 << TAG);
	mfc_read_tag_status_all();

	if (plan.mode == JQTEST_TASK_REFUSED)
		refused();
	else
		run();

	mfc_put(&plan, plan_ea, sizeof(plan), TAG, 0, 0);
	mfc_write_tag_mask(1 << TAG);
	mfc_read_tag_status_all();

	return 0;
}
