/*
 * rsx_vp_hal.h
 *
 *  Created on: Jan 23, 2013
 *      Author: mike
 */

#ifndef RSX_HAL_H_
#define RSX_HAL_H_

#include "hal.h"


#define CID_RSX_VP_IN_NAME			"rsx_vp_in"
#define CID_RSX_VP_IN_ID			16

#define CID_RSX_VP_OUT_NAME			"rsx_vp_out"
#define CID_RSX_VP_OUT_ID			17

#define PROFILE_RSX_VP_NAME			"rsx_vp"
#define PROFILE_RSX_VP_ID			6


/*
 * Resources of the RSX vertex processing engine (VPE).
 */
#define RSX_VP_MAX_CONSTANTS		468		/* c[0..467], float4 each */
#define RSX_VP_MAX_BOOL_CONSTANTS	32		/* b0..b31, static branch bits */
#define RSX_VP_MAX_TEXUNITS			4		/* vertex texture samplers, TXL only */
#define RSX_VP_MAX_TEMPS			48		/* R0..R47; more than 32 run two vertices at once, not three */
#define RSX_VP_MAX_ADDR_REGS		2		/* A0..A1 */
#define RSX_VP_MAX_INSTRUCTIONS		512
#define RSX_VP_NUM_INPUTS			16		/* v[0..15] */
#define RSX_VP_NUM_OUTPUTS			16		/* o[0..15] */

/*
 * Input attribute registers v[n].
 */
enum regApp2Vertex_rsx
{
	REG_AP2V_POSITION = 0, REG_AP2V_BLENDWEIGHT, REG_AP2V_NORMAL, REG_AP2V_COL0, REG_AP2V_COL1,
	REG_AP2V_FOGCOORD, REG_AP2V_PSIZE, REG_AP2V_BLENDINDICES,
	REG_AP2V_TEXCOORD0 = 8,REG_AP2V_TEXCOORD1,REG_AP2V_TEXCOORD2,REG_AP2V_TEXCOORD3,
	REG_AP2V_TEXCOORD4,REG_AP2V_TEXCOORD5,REG_AP2V_TEXCOORD6,REG_AP2V_TEXCOORD7
};

/*
 * Output registers o[n].
 *
 * Numbering follows the NV40 encoding used by nouveau (nv40_vertprog.h, NV40_VP_INST_DEST_*) and by
 * cgcomp's assembler, i.e. o[1]/o[2] = front colours, o[3]/o[4] = back colours.
 *
 * TEX9 has no register of its own: it takes all of o[6], so a program cannot also write the
 * point size or clip planes 3-5 (REG_V2FR_TEX9 below).
 */
enum regVertex2Frag_rsx
{
	REG_V2FR_HPOS = 0, REG_V2FR_COL0, REG_V2FR_COL1, REG_V2FR_BFC0,
	REG_V2FR_BFC1, REG_V2FR_FOGC, REG_V2FR_PSIZ, REG_V2FR_TEX0,
	REG_V2FR_TEX1, REG_V2FR_TEX2, REG_V2FR_TEX3, REG_V2FR_TEX4,
	REG_V2FR_TEX5, REG_V2FR_TEX6, REG_V2FR_TEX7, REG_V2FR_TEX8,

	/* TEXCOORD9: a pseudo register for o[PSIZ].xyzw, resolved with RSX_VP_TEX9_HWREG */
	REG_V2FR_TEX9,

	/*
	 * User clip distances are scalars packed into the unused components of the fog and point size
	 * outputs: CLP0-2 -> o[FOGC].yzw, CLP3-5 -> o[PSIZ].yzw (as in nouveau's nvfx_vertprog.c).
	 * These pseudo registers are resolved with the two macros below during code generation.
	 */
	REG_V2FR_CLP0 = 32, REG_V2FR_CLP1, REG_V2FR_CLP2, REG_V2FR_CLP3, REG_V2FR_CLP4, REG_V2FR_CLP5
};

#define RSX_VP_CLP_HWREG(n)			((n) < 3 ? REG_V2FR_FOGC : REG_V2FR_PSIZ)
#define RSX_VP_CLP_COMPONENT(n)		(1 + (n) % 3)	/* 1 = y, 2 = z, 3 = w */
#define RSX_VP_TEX9_HWREG			REG_V2FR_PSIZ

/*
 * Profile specific messages (6000-6999 are reserved for profiles, see errors.h).
 */
#define ERROR_SDD_RSX_VP_CONSTANTS_EXHAUSTED	6001, "uniform \"%s\" needs %d constant registers, but only %d of the RSX vertex program's 468 are left"
#define ERROR_D_RSX_VP_LITERALS_EXHAUSTED		6002, "no constant register left for literal values; the RSX vertex program has %d"
#define ERROR_S_RSX_VP_UNIFORM_TYPE				6004, "type of uniform \"%s\" cannot be placed in RSX vertex program constant registers"
#define ERROR_S_RSX_VP_NOT_YET					6005, "not yet supported by the RSX code generator: %s"
#define ERROR_D_RSX_VP_TOO_MANY_TEMPS			6006, "more values are live here than fit in the %d temporary registers of the RSX vertex program"
#define ERROR_DD_RSX_VP_TOO_MANY_INSNS			6007, "program has %d instructions; the RSX vertex program holds %d"
#define ERROR_S_RSX_VP_INTERNAL					6008, "internal error in the RSX code generator: %s"
#define ERROR_RSX_VP_DISCARD					6009, "discard is not available in vertex programs"
#define ERROR_RSX_VP_TEX9_PSIZE					6010, "TEXCOORD9 and PSIZE vertex outputs cannot be used in the same program: both are written to o[6]"
#define ERROR_RSX_VP_TEX9_CLP					6011, "TEXCOORD9 and CLP3/CLP4/CLP5 vertex outputs cannot be used in the same program: both are written to o[6]"

int RsxVpGetUsedConstRegs(void);

int RegisterProfile_rsx_vp(void);

#endif /* RSX_HAL_H_ */
