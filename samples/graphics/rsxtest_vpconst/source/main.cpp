// Test for rsxSetVertexProgramConstants: 8 or more vec4 constants in one call.
//
// 1. PPU check, no RSX: the call writes into a private command buffer, and every word it writes
//    and how far it moves context->current are compared with what they should be.
// 2. On screen: a vertex program colours eight quads from cols[0..7], all filled with one
//    rsxSetVertexProgramConstants call. Top row: red green blue yellow; bottom row:
//    cyan magenta white orange. With the old bug the bottom row repeats the top row.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <malloc.h>
#include <ppu-types.h>

#include <sys/process.h>

#include <io/pad.h>
#include <rsx/rsx.h>
#include <sysutil/sysutil.h>

#include "rsxutil.h"

#include "vpconst_vpo.h"
#include "vpconst_fp_fpo.h"

SYS_PROCESS_PARAM(1001, 0x100000);

static u32 running = 0;

static rsxVertexProgram *vpo = (rsxVertexProgram*)vpconst_vpo;
static rsxFragmentProgram *fpo = (rsxFragmentProgram*)vpconst_fp_fpo;
static void *vp_ucode = NULL;
static u32 fp_offset;

static const f32 colors[8][4] = {
	{1.0f, 0.0f, 0.0f, 1.0f},	// red
	{0.0f, 1.0f, 0.0f, 1.0f},	// green
	{0.0f, 0.0f, 1.0f, 1.0f},	// blue
	{1.0f, 1.0f, 0.0f, 1.0f},	// yellow
	{0.0f, 1.0f, 1.0f, 1.0f},	// cyan
	{1.0f, 0.0f, 1.0f, 1.0f},	// magenta
	{1.0f, 1.0f, 1.0f, 1.0f},	// white
	{1.0f, 0.5f, 0.0f, 1.0f},	// orange
};

extern "C" {
static void program_exit_callback()
{
	gcmSetWaitFlip(context);
	rsxFinish(context,1);
}

static void sysutil_exit_callback(u64 status,u64 param,void *usrdata)
{
	if(status==SYSUTIL_EXIT_GAME)
		running = 0;
}
}

// 40 floats: one full block of 32 (8 constants) and a rest of 8 (2 constants).
static int ppu_check()
{
	const int START = 10, COUNT = 40, BUFWORDS = 128;
	const u32 FILL = 0xdeadbeef;
	static u32 buf[BUFWORDS];
	f32 data[COUNT];
	gcmContextData ctx;
	int i, errors = 0;
	u32 advance;

	for(i=0;i<COUNT;i++) data[i] = (f32)(i + 1);
	for(i=0;i<BUFWORDS;i++) buf[i] = FILL;

	memset(&ctx,0,sizeof(ctx));
	ctx.begin = buf;
	ctx.current = buf;
	ctx.end = buf + BUFWORDS - 1;

	rsxSetVertexProgramConstants(&ctx,START,COUNT,data);

	advance = (u32)(ctx.current - ctx.begin);
	printf("ppu check: context->current moved %u words (expected 44)\n",advance);
	if(advance!=44) errors++;

	if(buf[1]!=(u32)START) { printf("  word 1: %u, expected %u (first block's constant)\n",buf[1],START); errors++; }
	for(i=0;i<32;i++) {
		if(memcmp(&buf[2 + i],&data[i],4)) {
			f32 f; memcpy(&f,&buf[2 + i],4);
			printf("  word %d: %g, expected %g\n",2 + i,f,data[i]);
			errors++;
		}
	}
	if(buf[35]!=(u32)START + 8) { printf("  word 35: %u, expected %u (rest's constant)\n",buf[35],START + 8); errors++; }
	for(i=0;i<8;i++) {
		if(memcmp(&buf[36 + i],&data[32 + i],4)) {
			f32 f; memcpy(&f,&buf[36 + i],4);
			printf("  word %d: %g, expected %g\n",36 + i,f,data[32 + i]);
			errors++;
		}
	}
	for(i=44;i<BUFWORDS;i++) {
		if(buf[i]!=FILL) { printf("  word %d written, past the end of the call\n",i); errors++; break; }
	}

	printf("ppu check: %s (%d errors)\n",errors ? "FAIL" : "PASS",errors);
	return errors;
}

static void init_shaders()
{
	u32 vpsize = 0, fpsize = 0;
	void *fp_ucode = NULL;
	u32 *fp_buffer;

	rsxVertexProgramGetUCode(vpo,&vp_ucode,&vpsize);
	rsxFragmentProgramGetUCode(fpo,&fp_ucode,&fpsize);
	fp_buffer = (u32*)rsxMemalign(64,fpsize);
	memcpy(fp_buffer,fp_ucode,fpsize);
	rsxAddressToOffset(fp_buffer,&fp_offset);
}

static void set_draw_env()
{
	f32 scale[4],offset[4];

	rsxSetColorMask(context,GCM_COLOR_MASK_B | GCM_COLOR_MASK_G | GCM_COLOR_MASK_R | GCM_COLOR_MASK_A);
	rsxSetColorMaskMrt(context,0);

	scale[0] = display_width*0.5f;
	scale[1] = display_height*-0.5f;
	scale[2] = 0.5f;
	scale[3] = 0.0f;
	offset[0] = display_width*0.5f;
	offset[1] = display_height*0.5f;
	offset[2] = 0.5f;
	offset[3] = 0.0f;
	rsxSetViewport(context,0,0,display_width,display_height,0.0f,1.0f,scale,offset);
	rsxSetScissor(context,0,0,display_width,display_height);

	rsxSetDepthTestEnable(context,GCM_FALSE);
	rsxSetCullFaceEnable(context,GCM_FALSE);
	rsxSetBlendEnable(context,GCM_FALSE);
	rsxSetShadeModel(context,GCM_SHADE_MODEL_FLAT);
	rsxSetUserClipPlaneControl(context,GCM_USER_CLIP_PLANE_DISABLE,GCM_USER_CLIP_PLANE_DISABLE,
		GCM_USER_CLIP_PLANE_DISABLE,GCM_USER_CLIP_PLANE_DISABLE,GCM_USER_CLIP_PLANE_DISABLE,
		GCM_USER_CLIP_PLANE_DISABLE);
}

static void draw_quad(int n,u32 colsStart)
{
	f32 w0[4] = {0,0,0,0}, w1[4] = {0,0,0,0};
	const f32 size = 0.4f, gap = 0.05f;
	f32 x0 = -0.875f + (n&3)*(size + gap);
	f32 y0 = (n < 4) ? 0.1f : -0.1f - size;
	f32 p[4][4] = {
		{x0,		y0,			0.5f,1.0f},
		{x0 + size,	y0,			0.5f,1.0f},
		{x0 + size,	y0 + size,	0.5f,1.0f},
		{x0,		y0 + size,	0.5f,1.0f},
	};
	int v;

	if(n < 4) w0[n] = 1.0f; else w1[n - 4] = 1.0f;

	rsxDrawVertexBegin(context,GCM_TYPE_QUADS);
	for(v=0;v<4;v++) {
		rsxDrawVertex4f(context,GCM_VERTEX_ATTRIB_TEX0,w0);
		rsxDrawVertex4f(context,GCM_VERTEX_ATTRIB_TEX1,w1);
		rsxDrawVertex4f(context,GCM_VERTEX_ATTRIB_POS,p[v]);
	}
	rsxDrawVertexEnd(context);
}

int main(int argc,const char *argv[])
{
	padInfo padinfo;
	padData paddata;
	void *host_addr = memalign(1024*1024,HOST_SIZE);
	rsxProgramConst *cols[8];
	u32 frame, i;
	int ok = 1;

	printf("vpconst started...\n");

	ppu_check();

	init_screen(host_addr,HOST_SIZE);
	ioPadInit(7);
	memset(&paddata, 0, sizeof(paddata));
	atexit(program_exit_callback);
	sysUtilRegisterCallback(0,sysutil_exit_callback,NULL);

	init_shaders();

	// cols must be eight consecutive constants for one call to fill them
	for(i=0;i<8;i++) {
		char name[16];
		sprintf(name,"cols[%u]",i);
		cols[i] = rsxVertexProgramGetConst(vpo,name);
		if(!cols[i]) { printf("no %s in the vertex program\n",name); ok = 0; break; }
		printf("%s: constant %u\n",name,cols[i]->index);
		if(i && cols[i]->index!=cols[0]->index + i) { printf("cols is not consecutive\n"); ok = 0; }
	}

	setRenderTarget(curr_fb);

	running = ok;
	for(frame=0;running && frame < 60*20;frame++) {
		sysUtilCheckCallback();

		ioPadGetInfo(&padinfo);
		for(i=0;i < MAX_PADS;i++) {
			if(padinfo.status[i]) {
				ioPadGetData(i,&paddata);
				if(paddata.BTN_CROSS) running = 0;
			}
		}

		set_draw_env();
		rsxSetClearColor(context,0x00202020);
		rsxSetClearDepthStencil(context,0xffff);
		rsxClearSurface(context,GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A |
								GCM_CLEAR_S | GCM_CLEAR_Z);

		rsxLoadVertexProgram(context,vpo,vp_ucode);
		rsxSetVertexProgramConstants(context,cols[0]->index,8*4,&colors[0][0]);
		rsxLoadFragmentProgramLocation(context,fpo,fp_offset,GCM_LOCATION_RSX);

		for(i=0;i<8;i++)
			draw_quad(i,cols[0]->index);

		flip();
	}

	printf("vpconst done...\n");
	return 0;
}
