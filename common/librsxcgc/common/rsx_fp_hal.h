/*
 * rsx_fp_hal.h
 *
 * The rsx_fp profile: fragment programs for the RSX.
 */

#ifndef RSX_FP_HAL_H_
#define RSX_FP_HAL_H_

#include "hal.h"

#define CID_RSX_FP_IN_NAME			"rsx_fp_in"
#define CID_RSX_FP_IN_ID			18

#define CID_RSX_FP_OUT_NAME			"rsx_fp_out"
#define CID_RSX_FP_OUT_ID			19

#define PROFILE_RSX_FP_NAME			"rsx_fp"
#define PROFILE_RSX_FP_ID			7

/*
 * Resources of the fragment program unit. It has no constant register file: every instruction
 * that reads a constant carries the value in its own slot, and the runtime patches uniforms
 * into those slots. Uniforms are therefore given numbers (c[n]) only to tell them apart.
 */
#define RSX_FP_MAX_UNIFORM_REGS		4096
#define RSX_FP_MAX_TEXUNITS			16
#define RSX_FP_MAX_TEMPS			48		/* R0..R47 */
#define RSX_FP_WORK_TEMPS			63		/* R0..R62: what the compiler may number before the registers are
										   allocated again (63 is RSX_FP_NO_DST) */
#define RSX_FP_MAX_HALF_TEMPS		48		/* H0..H47 */
#define RSX_FP_MAX_INSTRUCTIONS		4096
#define RSX_FP_MAX_LOOP_COUNT		255		/* LOOP iterations: a loop of unknown length stops after this */

/*
 * Input registers f[n] (the input field of the instruction).
 */
enum regFragIn_rsx
{
	REG_FPIN_WPOS = 0, REG_FPIN_COL0, REG_FPIN_COL1, REG_FPIN_FOGC,
	REG_FPIN_TEX0, REG_FPIN_TEX1, REG_FPIN_TEX2, REG_FPIN_TEX3, REG_FPIN_TEX4,
	REG_FPIN_TEX5, REG_FPIN_TEX6, REG_FPIN_TEX7, REG_FPIN_TEX8, REG_FPIN_TEX9,
	REG_FPIN_FACE
};

/*
 * Outputs: a fragment program leaves its results in temporary registers. The numbers are those
 * registers: COLOR0 in R0, COLOR1-3 in R2-R4, depth in R1.z.
 */
enum regFragOut_rsx
{
	REG_FPOUT_COLOR0 = 0, REG_FPOUT_DEPTH = 1, REG_FPOUT_COLOR1 = 2, REG_FPOUT_COLOR2 = 3,
	REG_FPOUT_COLOR3 = 4
};
#define RSX_FP_DEPTH_COMPONENT		2		/* z */

/*
 * Profile specific messages (6000-6999 are reserved for profiles, see errors.h).
 */
#define ERROR_S_RSX_FP_UNIFORM_TYPE				6101, "type of uniform \"%s\" cannot be used in an RSX fragment program"
#define ERROR_S_RSX_FP_TOO_MANY_UNIFORMS		6102, "uniform \"%s\" does not fit: the RSX fragment program profile numbers at most 4096 uniform registers"
#define ERROR_D_RSX_FP_TOO_MANY_TEMPS			6103, "more values are live here than fit in the %d temporary registers of the RSX fragment program"
#define ERROR_DD_RSX_FP_TOO_MANY_INSNS			6104, "program has %d instructions; the RSX fragment program holds %d"

int RegisterProfile_rsx_fp(void);

#endif /* RSX_FP_HAL_H_ */
