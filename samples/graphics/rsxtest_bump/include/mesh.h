#ifndef __MESH_H__
#define __MESH_H__

#include <vectormath/cpp/vectormath_aos.h>

using namespace Vectormath::Aos;

struct S3DVertex
{
	S3DVertex() {};
	S3DVertex(const Vector3& p,const Vector3& n,f32 tu,f32 tv)
		: pos(p),nrm(n),tan(0.0f,0.0f,0.0f,1.0f),u(tu),v(tv) {};

	Vector3 pos;
	Vector3 nrm;
	Vector4 tan;		// xyz: tangent along +u, w: +1 or -1, the handedness of the uv mapping

	f32 u,v;
};

struct SMeshBuffer
{
	SMeshBuffer() : indices(NULL),cnt_indices(0),vertices(NULL),cnt_vertices(0) {};

	// In the RSX's local memory, which takes no unaligned accesses: volatile, because -O2 would
	// merge neighbouring index writes into wider, unaligned ones.
	vu16 *indices;
	u32 cnt_indices;

	S3DVertex *vertices;
	u32 cnt_vertices;
};

#endif
