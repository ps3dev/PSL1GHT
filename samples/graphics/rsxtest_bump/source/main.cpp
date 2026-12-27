/*
 * rsxtest_bump: normal mapping with several moving point lights.
 *
 * Five meshes orbit the center and spin, lit per pixel by three colored point lights that move
 * between them. The surfaces are normal mapped from two procedural materials, bricks and
 * hammered metal. The shaders (shaders/bump.vcg, bump.fcg) are compiled at build time by rsx-cgc.
 *
 * Pad: cross quits, square turns the normal maps off and on, circle pauses the animation.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <malloc.h>
#include <math.h>
#include <ppu-types.h>

#include <sys/process.h>
#include <sys/systime.h>

#include <io/pad.h>
#include <rsx/rsx.h>
#include <sysutil/sysutil.h>

#include "mesh.h"
#include "rsxutil.h"

#include "bump_vpo.h"
#include "bump_fpo.h"
#include "emissive_vpo.h"
#include "emissive_fpo.h"

#define DEGTORAD(a)			( (a) *  0.01745329252f )

#define TEX_SIZE			256
#define NUM_LIGHTS			3

SYS_PROCESS_PARAM(1001, 0x100000);

u32 running = 0;

/* --------------------------------------------------------------------------------------------- */
/* Shaders                                                                                       */
/* --------------------------------------------------------------------------------------------- */

static rsxVertexProgram *bumpVP = (rsxVertexProgram*)bump_vpo;
static rsxFragmentProgram *bumpFP = (rsxFragmentProgram*)bump_fpo;
static rsxVertexProgram *emissiveVP = (rsxVertexProgram*)emissive_vpo;
static rsxFragmentProgram *emissiveFP = (rsxFragmentProgram*)emissive_fpo;

static void *bumpVPUCode = NULL;
static void *bumpFPUCode = NULL;
static u32 bumpFPSize = 0;
static void *emissiveVPUCode = NULL;
static void *emissiveFPUCode = NULL;
static u32 emissiveFPSize = 0;

// bump.vcg
static rsxProgramConst *bumpMVP;
static rsxProgramConst *bumpModel;

// bump.fcg
static rsxProgramConst *bumpLightPos[NUM_LIGHTS];
static rsxProgramConst *bumpLightCol[NUM_LIGHTS];
static rsxProgramConst *bumpEyePos;
static rsxProgramConst *bumpAmbientSky;
static rsxProgramConst *bumpAmbientGround;
static rsxProgramConst *bumpKs;
static rsxProgramConst *bumpShininess;
static rsxProgramConst *bumpScale;
static s32 diffuseUnit;
static s32 normalUnit;

// emissive.vcg / emissive.fcg
static rsxProgramConst *emissiveMVP;
static rsxProgramConst *emissiveColor;

/* --------------------------------------------------------------------------------------------- */
/* Scene                                                                                         */
/* --------------------------------------------------------------------------------------------- */

struct Material
{
	u32 diffuseOffset;		// rgb: albedo, a: specular mask
	u32 normalOffset;		// rgb: tangent-space normal
	f32 Ks[3];
	f32 shininess;
};

struct Object
{
	SMeshBuffer *mesh;
	Material *material;

	f32 orbitRadius;		// the path around the center
	f32 orbitSpeed;			// radians a second
	f32 orbitPhase;
	f32 height;
	f32 bobAmplitude;		// up and down, on a sine
	f32 bobSpeed;
	Vector3 spinAxis;
	f32 spinSpeed;			// radians a second

	// rsxSetFragmentProgramParameter writes the constants into the fragment program's microcode in
	// RSX memory. A draw that is still in the pipeline can read its program after the next one's
	// constants have been written, so each object gets a copy of its own.
	u32 fpOffset;
};

struct Light
{
	f32 color[3];			// linear, may be over 1
	f32 radius;				// it lights nothing beyond this distance
	f32 pathRadius;			// circles inside or outside the objects' ring, never through it
	f32 orbitSpeed;			// radians a second, negative goes the other way round
	f32 bobSpeed;			// up and down
	f32 wobbleSpeed;		// in and out a little
	f32 phase;
	u32 fpOffset;			// the marker's emissive program, see Object::fpOffset
};

static Material brick;
static Material metal;

static SMeshBuffer *sphere = NULL;
static SMeshBuffer *torus = NULL;
static SMeshBuffer *cube = NULL;
static SMeshBuffer *lightMarker = NULL;

static Object objects[] = {
	{ NULL, NULL, 6.0f,  0.35f, 0.0f,         0.0f, 0.8f, 0.9f, Vector3(1.0f,0.3f,0.0f), 0.9f, 0 },
	{ NULL, NULL, 6.0f,  0.35f, 2.0f*M_PI/5,  0.5f, 0.6f, 1.3f, Vector3(0.2f,1.0f,0.4f), 1.4f, 0 },
	{ NULL, NULL, 6.0f,  0.35f, 4.0f*M_PI/5, -0.3f, 0.7f, 1.1f, Vector3(0.0f,0.4f,1.0f), 0.7f, 0 },
	{ NULL, NULL, 6.0f,  0.35f, 6.0f*M_PI/5,  0.2f, 0.9f, 0.7f, Vector3(1.0f,1.0f,0.0f), 1.2f, 0 },
	{ NULL, NULL, 6.0f,  0.35f, 8.0f*M_PI/5,  0.0f, 0.5f, 1.5f, Vector3(0.3f,0.2f,1.0f), 0.8f, 0 },
};
#define NUM_OBJECTS			(sizeof(objects)/sizeof(objects[0]))

static Light lights[NUM_LIGHTS] = {
	{ { 1.40f, 1.20f, 1.00f }, 16.0f, 2.5f,  0.60f, 0.90f, 0.70f, 0.0f, 0 },	// warm white, inside the ring
	{ { 0.35f, 0.60f, 1.60f }, 14.0f, 9.5f, -0.25f, 0.70f, 0.55f, 2.1f, 0 },	// blue, outside
	{ { 1.60f, 0.70f, 0.20f }, 14.0f, 9.5f,  0.40f, 1.10f, 0.45f, 4.2f, 0 },	// orange, outside
};

static const f32 ambientSky[3] = { 0.050f, 0.060f, 0.080f };
static const f32 ambientGround[3] = { 0.030f, 0.022f, 0.018f };

static Matrix4 projMatrix;
static Point3 eyePos;
static Point3 lightPos[NUM_LIGHTS];

static bool bumpOn = true;
static bool paused = false;

extern "C" {
static void program_exit_callback()
{
	gcmSetWaitFlip(context);
	rsxFinish(context,1);
}

static void sysutil_exit_callback(u64 status,u64 param,void *usrdata)
{
	switch(status) {
		case SYSUTIL_EXIT_GAME:
			running = 0;
			break;
		case SYSUTIL_DRAW_BEGIN:
		case SYSUTIL_DRAW_END:
			break;
		default:
			break;
	}
}
}

/* --------------------------------------------------------------------------------------------- */
/* Meshes                                                                                        */
/* --------------------------------------------------------------------------------------------- */

static SMeshBuffer* allocMesh(u32 cntVertices,u32 cntIndices)
{
	SMeshBuffer *buffer = new SMeshBuffer();

	buffer->cnt_vertices = cntVertices;
	buffer->vertices = (S3DVertex*)rsxMemalign(128,cntVertices*sizeof(S3DVertex));
	buffer->cnt_indices = cntIndices;
	buffer->indices = (vu16*)rsxMemalign(128,cntIndices*sizeof(u16));

	return buffer;
}

/* The triangles of a grid of (nu + 1) x (nv + 1) vertices, row by row. They face the way of
   cross(dP/dv,dP/du), which the surfaces below make the outside. */
static void gridIndices(SMeshBuffer *buffer,u32 nu,u32 nv)
{
	u32 i,j,k = 0;
	const u32 pitch = nu + 1;

	for(j=0;j<nv;j++) {
		for(i=0;i<nu;i++) {
			const u16 a = j*pitch + i;
			const u16 b = a + pitch;
			const u16 c = b + 1;
			const u16 d = a + 1;

			buffer->indices[k++] = a;
			buffer->indices[k++] = b;
			buffer->indices[k++] = c;

			buffer->indices[k++] = a;
			buffer->indices[k++] = c;
			buffer->indices[k++] = d;
		}
	}
}

static SMeshBuffer* createSphere(f32 radius,u32 nu,u32 nv,f32 uRepeat,f32 vRepeat)
{
	u32 i,j,k = 0;
	SMeshBuffer *buffer = allocMesh((nu + 1)*(nv + 1),nu*nv*6);

	for(j=0;j<=nv;j++) {
		const f32 t = (f32)j/nv;
		const f32 phi = t*M_PI;					// from the top pole down
		for(i=0;i<=nu;i++) {
			const f32 s = (f32)i/nu;
			const f32 theta = s*2.0f*M_PI;		// around y; the last column repeats the first
			const Vector3 n(sinf(phi)*sinf(theta),cosf(phi),sinf(phi)*cosf(theta));

			buffer->vertices[k++] = S3DVertex(n*radius,n,s*uRepeat,t*vRepeat);
		}
	}
	gridIndices(buffer,nu,nv);

	return buffer;
}

static SMeshBuffer* createTorus(f32 ringRadius,f32 tubeRadius,u32 nu,u32 nv,f32 uRepeat,f32 vRepeat)
{
	u32 i,j,k = 0;
	SMeshBuffer *buffer = allocMesh((nu + 1)*(nv + 1),nu*nv*6);

	for(j=0;j<=nv;j++) {
		const f32 t = (f32)j/nv;
		const f32 phi = t*2.0f*M_PI;			// around the tube
		for(i=0;i<=nu;i++) {
			const f32 s = (f32)i/nu;
			const f32 theta = s*2.0f*M_PI;		// around the ring, in the xz plane
			const Vector3 radial(sinf(theta),0.0f,cosf(theta));
			const Vector3 n = radial*cosf(phi) - Vector3(0.0f,sinf(phi),0.0f);

			buffer->vertices[k++] = S3DVertex(radial*ringRadius + n*tubeRadius,n,s*uRepeat,t*vRepeat);
		}
	}
	gridIndices(buffer,nu,nv);

	return buffer;
}

/* Four vertices a face, so that every face has its own normal and texture mapping */
static SMeshBuffer* createCube(f32 size,f32 uvRepeat)
{
	// the face's normal, and the directions u and v run in; cross(right,up) == normal
	static const f32 faces[6][3][3] = {
		{ {  0, 0, 1 }, {  1, 0, 0 }, { 0, 1, 0 } },
		{ {  0, 0,-1 }, { -1, 0, 0 }, { 0, 1, 0 } },
		{ {  1, 0, 0 }, {  0, 0,-1 }, { 0, 1, 0 } },
		{ { -1, 0, 0 }, {  0, 0, 1 }, { 0, 1, 0 } },
		{ {  0, 1, 0 }, {  1, 0, 0 }, { 0, 0,-1 } },
		{ {  0,-1, 0 }, {  1, 0, 0 }, { 0, 0, 1 } },
	};
	static const f32 corners[4][2] = { { -1,-1 }, { 1,-1 }, { 1,1 }, { -1,1 } };
	u32 f,c;
	const f32 h = size*0.5f;
	SMeshBuffer *buffer = allocMesh(24,36);

	for(f=0;f<6;f++) {
		const Vector3 n(faces[f][0][0],faces[f][0][1],faces[f][0][2]);
		const Vector3 right(faces[f][1][0],faces[f][1][1],faces[f][1][2]);
		const Vector3 up(faces[f][2][0],faces[f][2][1],faces[f][2][2]);

		for(c=0;c<4;c++) {
			const f32 a = corners[c][0];
			const f32 b = corners[c][1];
			const Vector3 pos = (n + right*a + up*b)*h;

			// texture rows run down, so v runs against up
			buffer->vertices[f*4 + c] = S3DVertex(pos,n,(a + 1.0f)*0.5f*uvRepeat,(1.0f - b)*0.5f*uvRepeat);
		}

		buffer->indices[f*6 + 0] = f*4 + 0;
		buffer->indices[f*6 + 1] = f*4 + 1;
		buffer->indices[f*6 + 2] = f*4 + 2;
		buffer->indices[f*6 + 3] = f*4 + 0;
		buffer->indices[f*6 + 4] = f*4 + 2;
		buffer->indices[f*6 + 5] = f*4 + 3;
	}

	return buffer;
}

/* Each vertex's tangent: the direction u grows in along the surface, made perpendicular to the
   normal. w says whether v grows along cross(normal,tangent) (+1) or against it (-1). */
static void computeTangents(SMeshBuffer *mesh)
{
	u32 i;
	Vector3 *tan = new Vector3[mesh->cnt_vertices];
	Vector3 *bin = new Vector3[mesh->cnt_vertices];

	for(i=0;i<mesh->cnt_vertices;i++) {
		tan[i] = Vector3(0.0f);
		bin[i] = Vector3(0.0f);
	}

	for(i=0;i<mesh->cnt_indices;i+=3) {
		const u16 i0 = mesh->indices[i + 0];
		const u16 i1 = mesh->indices[i + 1];
		const u16 i2 = mesh->indices[i + 2];
		const S3DVertex& v0 = mesh->vertices[i0];
		const S3DVertex& v1 = mesh->vertices[i1];
		const S3DVertex& v2 = mesh->vertices[i2];

		const Vector3 e1 = v1.pos - v0.pos;
		const Vector3 e2 = v2.pos - v0.pos;
		const f32 du1 = v1.u - v0.u, dv1 = v1.v - v0.v;
		const f32 du2 = v2.u - v0.u, dv2 = v2.v - v0.v;
		const f32 det = du1*dv2 - du2*dv1;

		if(fabsf(det) < 1e-12f) continue;

		const f32 r = 1.0f/det;
		const Vector3 sdir = (e1*dv2 - e2*dv1)*r;
		const Vector3 tdir = (e2*du1 - e1*du2)*r;

		tan[i0] += sdir; tan[i1] += sdir; tan[i2] += sdir;
		bin[i0] += tdir; bin[i1] += tdir; bin[i2] += tdir;
	}

	for(i=0;i<mesh->cnt_vertices;i++) {
		const Vector3 n = mesh->vertices[i].nrm;
		Vector3 t = tan[i] - n*dot(n,tan[i]);

		if(lengthSqr(t) < 1e-12f) {
			// no triangle gave it a direction (a pole): any perpendicular will do
			t = cross(n,fabsf(n.getX()) < 0.9f ? Vector3::xAxis() : Vector3::yAxis());
		}
		t = normalize(t);

		const f32 w = dot(cross(n,t),bin[i]) < 0.0f ? -1.0f : 1.0f;
		mesh->vertices[i].tan = Vector4(t,w);
	}

	delete [] tan;
	delete [] bin;
}

/* --------------------------------------------------------------------------------------------- */
/* Procedural textures                                                                           */
/* --------------------------------------------------------------------------------------------- */

static inline u32 hash2(u32 x,u32 y,u32 seed)
{
	u32 h = x*0x8da6b343u ^ y*0xd8163841u ^ seed*0xcb1ab31fu;
	h ^= h >> 13;
	h *= 0x5bd1e995u;
	h ^= h >> 15;
	return h;
}

static inline f32 rand2(u32 x,u32 y,u32 seed)
{
	return (hash2(x,y,seed) & 0xffffff)/16777215.0f;
}

static inline f32 clampf(f32 x,f32 lo,f32 hi)
{
	return x < lo ? lo : (x > hi ? hi : x);
}

static inline f32 smoothstepf(f32 e0,f32 e1,f32 x)
{
	const f32 t = clampf((x - e0)/(e1 - e0),0.0f,1.0f);
	return t*t*(3.0f - 2.0f*t);
}

/* Value noise in 0..1 that repeats over the texture: cellsX x cellsY lattice cells across it */
static f32 tiledNoise(f32 x,f32 y,u32 cellsX,u32 cellsY,u32 seed)
{
	const f32 fx = x*cellsX/TEX_SIZE;
	const f32 fy = y*cellsY/TEX_SIZE;
	const s32 ix = (s32)floorf(fx);
	const s32 iy = (s32)floorf(fy);
	const f32 tx = smoothstepf(0.0f,1.0f,fx - ix);
	const f32 ty = smoothstepf(0.0f,1.0f,fy - iy);
	const u32 x0 = ((ix % cellsX) + cellsX) % cellsX, x1 = (x0 + 1) % cellsX;
	const u32 y0 = ((iy % cellsY) + cellsY) % cellsY, y1 = (y0 + 1) % cellsY;

	const f32 a = rand2(x0,y0,seed), b = rand2(x1,y0,seed);
	const f32 c = rand2(x0,y1,seed), d = rand2(x1,y1,seed);

	return (a + (b - a)*tx) + ((c + (d - c)*tx) - (a + (b - a)*tx))*ty;
}

static inline u32 packARGB(f32 a,f32 r,f32 g,f32 b)
{
	return ((u32)(clampf(a,0.0f,1.0f)*255.0f + 0.5f) << 24) |
		   ((u32)(clampf(r,0.0f,1.0f)*255.0f + 0.5f) << 16) |
		   ((u32)(clampf(g,0.0f,1.0f)*255.0f + 0.5f) <<  8) |
		   ((u32)(clampf(b,0.0f,1.0f)*255.0f + 0.5f));
}

static u32* allocTexture(u32 *offset)
{
	u32 *texels = (u32*)rsxMemalign(128,TEX_SIZE*TEX_SIZE*4);
	rsxAddressToOffset(texels,offset);
	return texels;
}

/* A tangent-space normal map from a height field that repeats, by central differences. x is +u
   and y (the texture's rows) is +v, as the tangent and binormal are in bump.vcg. */
static void heightToNormalMap(const f32 *height,f32 strength,u32 *texels)
{
	u32 x,y;

	for(y=0;y<TEX_SIZE;y++) {
		const u32 ym = (y + TEX_SIZE - 1) % TEX_SIZE, yp = (y + 1) % TEX_SIZE;
		for(x=0;x<TEX_SIZE;x++) {
			const u32 xm = (x + TEX_SIZE - 1) % TEX_SIZE, xp = (x + 1) % TEX_SIZE;
			const f32 dx = (height[y*TEX_SIZE + xp] - height[y*TEX_SIZE + xm])*0.5f;
			const f32 dy = (height[yp*TEX_SIZE + x] - height[ym*TEX_SIZE + x])*0.5f;
			const Vector3 n = normalize(Vector3(-dx*strength,-dy*strength,1.0f));

			texels[y*TEX_SIZE + x] = packARGB(1.0f,n.getX()*0.5f + 0.5f,n.getY()*0.5f + 0.5f,n.getZ()*0.5f + 0.5f);
		}
	}
}

/* Bricks in a running bond: 4 a row, 8 rows, every other row offset by half a brick */
static void createBrickMaterial(Material *m)
{
	const u32 brickW = 64, brickH = 32;
	const f32 mortar = 2.5f, bevel = 4.0f;
	f32 *height = (f32*)malloc(TEX_SIZE*TEX_SIZE*sizeof(f32));
	u32 *diffuse = allocTexture(&m->diffuseOffset);
	u32 *normal = allocTexture(&m->normalOffset);
	u32 x,y;

	for(y=0;y<TEX_SIZE;y++) {
		const u32 row = y/brickH;
		const u32 shift = (row & 1) ? brickW/2 : 0;
		for(x=0;x<TEX_SIZE;x++) {
			const u32 bx = (x + shift) % TEX_SIZE;
			const u32 col = bx/brickW;
			const f32 lx = (bx % brickW) + 0.5f;
			const f32 ly = (y % brickH) + 0.5f;
			const f32 edge = fminf(fminf(lx,brickW - lx),fminf(ly,brickH - ly));

			const f32 grain = tiledNoise(x,y,32,32,1);
			const f32 blotch = tiledNoise(x,y,8,8,2);
			const f32 face = edge < mortar ? 0.0f : sqrtf(smoothstepf(mortar,mortar + bevel,edge));

			height[y*TEX_SIZE + x] = face*0.8f + grain*0.12f + blotch*0.08f;

			const f32 tint = 0.75f + 0.4f*rand2(col,row,7);
			const f32 r = (0.60f + 0.10f*blotch)*tint;
			const f32 g = (0.27f + 0.05f*grain)*tint;
			const f32 b = (0.19f + 0.04f*grain)*tint;
			const f32 mg = 0.50f + 0.10f*grain;
			const f32 k = smoothstepf(mortar - 0.5f,mortar + 1.0f,edge);	// 0: mortar, 1: brick

			diffuse[y*TEX_SIZE + x] = packARGB(0.08f + 0.30f*k*(0.6f + 0.4f*grain),
											   mg + (r - mg)*k,mg*0.97f + (g - mg*0.97f)*k,mg*0.92f + (b - mg*0.92f)*k);
		}
	}
	heightToNormalMap(height,3.0f,normal);
	free(height);

	m->Ks[0] = 0.30f; m->Ks[1] = 0.28f; m->Ks[2] = 0.26f;
	m->shininess = 24.0f;
}

/* Hammered metal: round dents, one somewhere in each cell of an 8 x 8 grid, over a brushed grain */
static void createMetalMaterial(Material *m)
{
	const s32 cells = 8, cellSize = TEX_SIZE/cells;
	f32 *height = (f32*)malloc(TEX_SIZE*TEX_SIZE*sizeof(f32));
	u32 *diffuse = allocTexture(&m->diffuseOffset);
	u32 *normal = allocTexture(&m->normalOffset);
	s32 x,y,cx,cy;

	for(y=0;y<TEX_SIZE;y++) {
		for(x=0;x<TEX_SIZE;x++) {
			const s32 ox = x/cellSize, oy = y/cellSize;
			f32 dent = 0.0f;

			// the dents of this cell and its neighbors, wrapping around the texture's edges
			for(cy=oy - 1;cy<=oy + 1;cy++) {
				for(cx=ox - 1;cx<=ox + 1;cx++) {
					const u32 wx = (cx + cells) % cells, wy = (cy + cells) % cells;
					const f32 px = cx*cellSize + 4.0f + rand2(wx,wy,11)*(cellSize - 8.0f);
					const f32 py = cy*cellSize + 4.0f + rand2(wx,wy,12)*(cellSize - 8.0f);
					const f32 radius = 10.0f + rand2(wx,wy,13)*10.0f;
					const f32 dx = x + 0.5f - px, dy = y + 0.5f - py;
					const f32 q = 1.0f - (dx*dx + dy*dy)/(radius*radius);

					if(q > 0.0f) dent += q*q;
				}
			}

			const f32 brushed = tiledNoise(x,y,4,128,21);
			height[y*TEX_SIZE + x] = 1.0f - 0.9f*fminf(dent,1.2f) + 0.03f*brushed;

			const f32 shade = (0.88f + 0.12f*brushed)*(1.0f - 0.15f*fminf(dent,1.0f));
			diffuse[y*TEX_SIZE + x] = packARGB(0.85f + 0.15f*brushed,0.52f*shade,0.52f*shade,0.55f*shade);
		}
	}
	heightToNormalMap(height,4.0f,normal);
	free(height);

	m->Ks[0] = 0.95f; m->Ks[1] = 0.92f; m->Ks[2] = 0.88f;
	m->shininess = 64.0f;
}

static void bindTexture(u8 unit,u32 offset)
{
	gcmTexture texture;

	texture.format		= (GCM_TEXTURE_FORMAT_A8R8G8B8 | GCM_TEXTURE_FORMAT_LIN);
	texture.mipmap		= 1;
	texture.dimension	= GCM_TEXTURE_DIMS_2D;
	texture.cubemap		= GCM_FALSE;
	texture.remap		= ((GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_B_SHIFT) |
						   (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_G_SHIFT) |
						   (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_R_SHIFT) |
						   (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_A_SHIFT) |
						   (GCM_TEXTURE_REMAP_COLOR_B << GCM_TEXTURE_REMAP_COLOR_B_SHIFT) |
						   (GCM_TEXTURE_REMAP_COLOR_G << GCM_TEXTURE_REMAP_COLOR_G_SHIFT) |
						   (GCM_TEXTURE_REMAP_COLOR_R << GCM_TEXTURE_REMAP_COLOR_R_SHIFT) |
						   (GCM_TEXTURE_REMAP_COLOR_A << GCM_TEXTURE_REMAP_COLOR_A_SHIFT));
	texture.width		= TEX_SIZE;
	texture.height		= TEX_SIZE;
	texture.depth		= 1;
	texture.location	= GCM_LOCATION_RSX;
	texture.pitch		= TEX_SIZE*4;
	texture.offset		= offset;

	rsxLoadTexture(context,unit,&texture);
	rsxTextureControl(context,unit,GCM_TRUE,0<<8,12<<8,GCM_TEXTURE_MAX_ANISO_1);
	rsxTextureFilter(context,unit,0,GCM_TEXTURE_LINEAR,GCM_TEXTURE_LINEAR,GCM_TEXTURE_CONVOLUTION_QUINCUNX);
	rsxTextureWrapMode(context,unit,GCM_TEXTURE_REPEAT,GCM_TEXTURE_REPEAT,GCM_TEXTURE_REPEAT,
					   GCM_TEXTURE_UNSIGNED_REMAP_NORMAL,GCM_TEXTURE_ZFUNC_LESS,0);
}

/* --------------------------------------------------------------------------------------------- */
/* Shader setup                                                                                  */
/* --------------------------------------------------------------------------------------------- */

static rsxProgramConst* vpConst(rsxVertexProgram *vp,const char *name)
{
	rsxProgramConst *c = rsxVertexProgramGetConst(vp,name);
	if(!c) printf("warning: the vertex program has no constant %s\n",name);
	return c;
}

static rsxProgramConst* fpConst(rsxFragmentProgram *fp,const char *name)
{
	rsxProgramConst *c = rsxFragmentProgramGetConst(fp,name);
	if(!c) printf("warning: the fragment program has no constant %s\n",name);
	return c;
}

static s32 fpSampler(rsxFragmentProgram *fp,const char *name)
{
	s32 unit = rsxFragmentProgramGetAttribIndex(fp,name);
	if(unit < 0) printf("warning: the fragment program has no sampler %s\n",name);
	return unit;
}

/* A copy of a fragment program's microcode in RSX memory, for one draw's constants */
static u32 copyFragmentProgram(const void *ucode,u32 size)
{
	u32 offset;
	void *buffer = rsxMemalign(64,size);

	memcpy(buffer,ucode,size);
	rsxAddressToOffset(buffer,&offset);
	return offset;
}

static void init_shaders()
{
	u32 vpsize;
	char name[16];

	rsxVertexProgramGetUCode(bumpVP,&bumpVPUCode,&vpsize);
	rsxFragmentProgramGetUCode(bumpFP,&bumpFPUCode,&bumpFPSize);
	printf("bump: vp %u bytes, fp %u bytes\n",vpsize,bumpFPSize);

	bumpMVP = vpConst(bumpVP,"mvpMatrix");
	bumpModel = vpConst(bumpVP,"modelMatrix");

	for(u32 i=0;i<NUM_LIGHTS;i++) {
		snprintf(name,sizeof(name),"lightPos%u",i);
		bumpLightPos[i] = fpConst(bumpFP,name);
		snprintf(name,sizeof(name),"lightCol%u",i);
		bumpLightCol[i] = fpConst(bumpFP,name);
	}
	bumpEyePos = fpConst(bumpFP,"eyePosition");
	bumpAmbientSky = fpConst(bumpFP,"ambientSky");
	bumpAmbientGround = fpConst(bumpFP,"ambientGround");
	bumpKs = fpConst(bumpFP,"Ks");
	bumpShininess = fpConst(bumpFP,"shininess");
	bumpScale = fpConst(bumpFP,"bumpScale");
	diffuseUnit = fpSampler(bumpFP,"diffuseMap");
	normalUnit = fpSampler(bumpFP,"normalMap");

	rsxVertexProgramGetUCode(emissiveVP,&emissiveVPUCode,&vpsize);
	rsxFragmentProgramGetUCode(emissiveFP,&emissiveFPUCode,&emissiveFPSize);
	printf("emissive: vp %u bytes, fp %u bytes\n",vpsize,emissiveFPSize);

	emissiveMVP = vpConst(emissiveVP,"mvpMatrix");
	emissiveColor = fpConst(emissiveFP,"color");
}

/* --------------------------------------------------------------------------------------------- */
/* Drawing                                                                                       */
/* --------------------------------------------------------------------------------------------- */

static void setDrawEnv()
{
	rsxSetColorMask(context,GCM_COLOR_MASK_B |
							GCM_COLOR_MASK_G |
							GCM_COLOR_MASK_R |
							GCM_COLOR_MASK_A);

	rsxSetColorMaskMrt(context,0);

	u16 x,y,w,h;
	f32 min, max;
	f32 scale[4],offset[4];

	x = 0;
	y = 0;
	w = display_width;
	h = display_height;
	min = 0.0f;
	max = 1.0f;
	scale[0] = w*0.5f;
	scale[1] = h*-0.5f;
	scale[2] = (max - min)*0.5f;
	scale[3] = 0.0f;
	offset[0] = x + w*0.5f;
	offset[1] = y + h*0.5f;
	offset[2] = (max + min)*0.5f;
	offset[3] = 0.0f;

	rsxSetViewport(context,x, y, w, h, min, max, scale, offset);
	rsxSetScissor(context,x,y,w,h);

	rsxSetDepthTestEnable(context,GCM_TRUE);
	rsxSetDepthFunc(context,GCM_LESS);
	rsxSetShadeModel(context,GCM_SHADE_MODEL_SMOOTH);
	rsxSetDepthWriteEnable(context,1);
	rsxSetFrontFace(context,GCM_FRONTFACE_CCW);
}

static void bindMesh(const SMeshBuffer *mesh)
{
	u32 offset;

	rsxAddressToOffset(&mesh->vertices[0].pos,&offset);
	rsxBindVertexArrayAttrib(context,GCM_VERTEX_ATTRIB_POS,0,offset,sizeof(S3DVertex),3,GCM_VERTEX_DATA_TYPE_F32,GCM_LOCATION_RSX);

	rsxAddressToOffset(&mesh->vertices[0].nrm,&offset);
	rsxBindVertexArrayAttrib(context,GCM_VERTEX_ATTRIB_NORMAL,0,offset,sizeof(S3DVertex),3,GCM_VERTEX_DATA_TYPE_F32,GCM_LOCATION_RSX);

	rsxAddressToOffset(&mesh->vertices[0].u,&offset);
	rsxBindVertexArrayAttrib(context,GCM_VERTEX_ATTRIB_TEX0,0,offset,sizeof(S3DVertex),2,GCM_VERTEX_DATA_TYPE_F32,GCM_LOCATION_RSX);

	rsxAddressToOffset(&mesh->vertices[0].tan,&offset);
	rsxBindVertexArrayAttrib(context,GCM_VERTEX_ATTRIB_TANGENT,0,offset,sizeof(S3DVertex),4,GCM_VERTEX_DATA_TYPE_F32,GCM_LOCATION_RSX);
}

static void drawMesh(const SMeshBuffer *mesh)
{
	u32 offset;

	rsxAddressToOffset((void*)&mesh->indices[0],&offset);
	rsxDrawIndexArray(context,GCM_TYPE_TRIANGLES,offset,mesh->cnt_indices,GCM_INDEX_TYPE_16B,GCM_LOCATION_RSX);
}

/* The vertex programs multiply mul(M,v): they take a matrix row by row, so it goes in transposed */
static void setMatrix(rsxVertexProgram *vp,rsxProgramConst *param,const Matrix4& m)
{
	Matrix4 rows = transpose(m);
	rsxSetVertexProgramParameter(context,vp,param,(f32*)&rows);
}

static Matrix4 objectMatrix(const Object& o,f32 time)
{
	const f32 angle = o.orbitPhase + time*o.orbitSpeed;
	const Vector3 position(o.orbitRadius*sinf(angle),
						   o.height + o.bobAmplitude*sinf(time*o.bobSpeed + o.orbitPhase),
						   o.orbitRadius*cosf(angle));

	return Matrix4::translation(position)*Matrix4::rotation(time*o.spinSpeed,normalize(o.spinAxis));
}

static void updateLights(f32 time)
{
	for(u32 i=0;i<NUM_LIGHTS;i++) {
		const Light& l = lights[i];
		const f32 angle = time*l.orbitSpeed + l.phase;
		const f32 radius = l.pathRadius + 0.8f*sinf(time*l.wobbleSpeed + l.phase);

		lightPos[i] = Point3(radius*sinf(angle),
							 1.0f + 2.5f*sinf(time*l.bobSpeed + l.phase*1.7f),
							 radius*cosf(angle));
	}
}

static void drawFrame(f32 time)
{
	u32 i;
	const Matrix4 viewMatrix = Matrix4::lookAt(eyePos,Point3(0.0f,0.0f,0.0f),Vector3(0.0f,1.0f,0.0f));
	const Matrix4 viewProj = projMatrix*viewMatrix;
	const f32 bump = bumpOn ? 1.0f : 0.0f;

	setDrawEnv();

	rsxSetClearColor(context,0x00080a10);
	rsxSetClearDepthStencil(context,0xffffff00);
	rsxClearSurface(context,GCM_CLEAR_R |
							GCM_CLEAR_G |
							GCM_CLEAR_B |
							GCM_CLEAR_A |
							GCM_CLEAR_S |
							GCM_CLEAR_Z);

	rsxSetZMinMaxControl(context,GCM_FALSE, GCM_TRUE, GCM_FALSE);

	for(i=0;i<8;i++)
		rsxSetViewportClip(context,i,display_width,display_height);

	rsxSetUserClipPlaneControl(context,GCM_USER_CLIP_PLANE_DISABLE,
									   GCM_USER_CLIP_PLANE_DISABLE,
									   GCM_USER_CLIP_PLANE_DISABLE,
									   GCM_USER_CLIP_PLANE_DISABLE,
									   GCM_USER_CLIP_PLANE_DISABLE,
									   GCM_USER_CLIP_PLANE_DISABLE);

	rsxSetCullFace(context,GCM_CULL_BACK);
	rsxSetCullFaceEnable(context,GCM_TRUE);

	// the normal-mapped objects
	rsxLoadVertexProgram(context,bumpVP,bumpVPUCode);
	for(i=0;i<NUM_OBJECTS;i++) {
		const Object& o = objects[i];
		const Matrix4 model = objectMatrix(o,time);
		f32 lightCol[4];

		rsxInvalidateTextureCache(context,GCM_INVALIDATE_TEXTURE);
		bindTexture(diffuseUnit,o.material->diffuseOffset);
		bindTexture(normalUnit,o.material->normalOffset);

		setMatrix(bumpVP,bumpMVP,viewProj*model);
		setMatrix(bumpVP,bumpModel,model);

		for(u32 l=0;l<NUM_LIGHTS;l++) {
			lightCol[0] = lights[l].color[0];
			lightCol[1] = lights[l].color[1];
			lightCol[2] = lights[l].color[2];
			lightCol[3] = 1.0f/(lights[l].radius*lights[l].radius);

			rsxSetFragmentProgramParameter(context,bumpFP,bumpLightPos[l],(f32*)&lightPos[l],o.fpOffset,GCM_LOCATION_RSX);
			rsxSetFragmentProgramParameter(context,bumpFP,bumpLightCol[l],lightCol,o.fpOffset,GCM_LOCATION_RSX);
		}
		rsxSetFragmentProgramParameter(context,bumpFP,bumpEyePos,(f32*)&eyePos,o.fpOffset,GCM_LOCATION_RSX);
		rsxSetFragmentProgramParameter(context,bumpFP,bumpAmbientSky,ambientSky,o.fpOffset,GCM_LOCATION_RSX);
		rsxSetFragmentProgramParameter(context,bumpFP,bumpAmbientGround,ambientGround,o.fpOffset,GCM_LOCATION_RSX);
		rsxSetFragmentProgramParameter(context,bumpFP,bumpKs,o.material->Ks,o.fpOffset,GCM_LOCATION_RSX);
		rsxSetFragmentProgramParameter(context,bumpFP,bumpShininess,&o.material->shininess,o.fpOffset,GCM_LOCATION_RSX);
		rsxSetFragmentProgramParameter(context,bumpFP,bumpScale,&bump,o.fpOffset,GCM_LOCATION_RSX);
		rsxLoadFragmentProgramLocation(context,bumpFP,o.fpOffset,GCM_LOCATION_RSX);

		bindMesh(o.mesh);
		drawMesh(o.mesh);
	}

	// a small sphere in the color of each light, where it is
	rsxLoadVertexProgram(context,emissiveVP,emissiveVPUCode);
	bindMesh(lightMarker);
	for(i=0;i<NUM_LIGHTS;i++) {
		const f32 *c = lights[i].color;
		const f32 m = fmaxf(c[0],fmaxf(c[1],c[2]));
		const f32 color[3] = { c[0]/m, c[1]/m, c[2]/m };

		setMatrix(emissiveVP,emissiveMVP,viewProj*Matrix4::translation(Vector3(lightPos[i])));
		rsxSetFragmentProgramParameter(context,emissiveFP,emissiveColor,color,lights[i].fpOffset,GCM_LOCATION_RSX);
		rsxLoadFragmentProgramLocation(context,emissiveFP,lights[i].fpOffset,GCM_LOCATION_RSX);
		drawMesh(lightMarker);
	}

	// the debug font draws its quads either way round
	rsxSetCullFaceEnable(context,GCM_FALSE);
}

/* --------------------------------------------------------------------------------------------- */

static void init_scene()
{
	u32 i;

	createBrickMaterial(&brick);
	createMetalMaterial(&metal);

	sphere = createSphere(1.5f,48,24,3.0f,2.0f);
	torus = createTorus(1.5f,0.6f,64,24,6.0f,1.0f);
	cube = createCube(2.2f,1.0f);
	lightMarker = createSphere(0.15f,12,6,1.0f,1.0f);

	computeTangents(sphere);
	computeTangents(torus);
	computeTangents(cube);

	SMeshBuffer *meshes[NUM_OBJECTS] = { torus, cube, sphere, torus, cube };
	Material *materials[NUM_OBJECTS] = { &metal, &brick, &metal, &brick, &metal };

	for(i=0;i<NUM_OBJECTS;i++) {
		objects[i].mesh = meshes[i];
		objects[i].material = materials[i];
		objects[i].fpOffset = copyFragmentProgram(bumpFPUCode,bumpFPSize);
	}
	for(i=0;i<NUM_LIGHTS;i++)
		lights[i].fpOffset = copyFragmentProgram(emissiveFPUCode,emissiveFPSize);
}

int main(int argc,const char *argv[])
{
	padInfo padinfo;
	padData paddata;
	u32 prevButtons = 0;
	f32 time = 0.0f;
	void *host_addr = memalign(HOST_ADDR_ALIGNMENT,HOSTBUFFER_SIZE);

	memset(&paddata, 0, sizeof(paddata));

	printf("rsxtest_bump started...\n");

	init_screen(host_addr,HOSTBUFFER_SIZE);
	ioPadInit(7);
	init_shaders();
	init_scene();

	DebugFont::init();
	DebugFont::setScreenRes(display_width, display_height);

	atexit(program_exit_callback);
	sysUtilRegisterCallback(0,sysutil_exit_callback,NULL);

	projMatrix = Matrix4::perspective(DEGTORAD(45.0f),aspect_ratio,1.0f,100.0f);

	setDrawEnv();
	setRenderTarget(curr_fb);

	s64 last = sysGetSystemTime();

	running = 1;
	while(running) {
		u32 buttons = 0;

		sysUtilCheckCallback();

		ioPadGetInfo(&padinfo);
		for(int i=0; i < MAX_PADS; i++){
			if(padinfo.status[i]){
				ioPadGetData(i, &paddata);

				if(paddata.BTN_CROSS) goto done;
				if(paddata.BTN_SQUARE) buttons |= 1;
				if(paddata.BTN_CIRCLE) buttons |= 2;
			}
		}

		// act on a press, not while it is held
		const u32 pressed = buttons & ~prevButtons;
		prevButtons = buttons;
		if(pressed & 1) bumpOn = !bumpOn;
		if(pressed & 2) paused = !paused;

		const s64 now = sysGetSystemTime();
		const f32 dt = (now - last)*1e-6f;
		last = now;
		if(!paused) time += dt;

		// the camera drifts slowly round the scene, looking slightly down
		const f32 camAngle = time*0.12f;
		eyePos = Point3(17.0f*sinf(camAngle),6.5f,17.0f*cosf(camAngle));
		updateLights(time);

		drawFrame(time);

		DebugFont::setPosition(10, 10);
		DebugFont::setColor(1.0f, 1.0f, 1.0f, 1.0f);
		DebugFont::print("rsxtest_bump - normal mapping, 3 point lights");

		DebugFont::setPosition(10, 10 + DebugFont::getGlyphHeight());
		DebugFont::setColor(0.7f, 0.8f, 1.0f, 1.0f);
		DebugFont::printf("[]: bump %s   O: %s   X: quit   %.1f ms",
						  bumpOn ? "on " : "off",paused ? "resume" : "pause ",dt*1000.0f);

		flip();
	}

done:
	printf("rsxtest_bump done...\n");
	DebugFont::shutdown();
	program_exit_callback();
	return 0;
}
