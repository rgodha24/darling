// EXPECT: valid
// A buffer of arrays (device array<float, 4>*): b[i] is a whole array, 16 bytes from the next, not an element.
// DISASM-MATCH: OpDecorate %_runtimearr__struct_[0-9]+ ArrayStride 16
// DISASM-MATCH: OpDecorate %_arr_float_uint_4[_0-9]* ArrayStride 4
#include <metal_stdlib>
using namespace metal;
kernel void k(device array<float, 4>* b [[buffer(0)]], uint i [[thread_position_in_grid]])
{
    b[i][0] = 1.0f;
}
