// EXPECT: valid
// DISASM-MATCH: OpDecorate %_arr_v4float_uint_2[_0-9]* ArrayStride 16
// Pointers to array<T, N>: an entry parameter, a struct member, a helper parameter, a cast-free index, size() and
// an array of vectors and of structs. Each result is an element read or written through the pointer.
#include <metal_stdlib>
using namespace metal;
struct Pair { float2 a; uint b; };
struct Vars {
	const device array<uint, 4>* words;
	device array<float4, 2>* out;
	const constant array<Pair, 2>* pairs;
};
static uint pick(const device array<uint, 4>* p, uint i) {
	return (*p)[i & 3u];
}
kernel void main0(const device array<uint, 4>* words [[buffer(0)]], device array<float4, 2>* out [[buffer(1)]],
	const constant array<Pair, 2>* pairs [[buffer(2)]], uint id [[thread_position_in_grid]]) {
	Vars const vars = Vars{.words = words, .out = out, .pairs = pairs};
	const uint n = uint((*vars.words).size());
	const uint slot = id & 1u;
	(*vars.out)[slot] = float4(float((*vars.words)[id % n]), float(pick(vars.words, id + 1u)), (*vars.pairs)[slot].a.y,
		float((*vars.pairs)[slot].b));
	(*out)[slot].w += float((*words)[3]);
}
