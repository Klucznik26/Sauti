// Naglowki publiczne MaktabaSauti w C++17: musza sie kompilowac bez ostrzezen i dawac sie uzywac z C++ (extern "C", brak slow kluczowych C++ jako nazw).
#include "maktabasauti/maktabasauti.h"
#include "maktabasauti/maktabasauti_codec.h"
#include "maktabasauti/maktabasauti_md1.h"
#include "maktabasauti/maktabasauti_mpt.h"
#include <cstdio>
#include <cstddef>

static_assert(offsetof(maktabasauti_md1_resources_t, struct_size) == 0, "MD1 resource layout");
static_assert(offsetof(maktabasauti_mpt_resources_t, struct_size) == 0, "MPT resource layout");
static_assert(sizeof(maktabasauti_result_t) == 4, "result");
static_assert(MAKTABASAUTI_E_IO == -3, "io");

int main() {
    maktabasauti_open_params_t p = {};
    p.struct_size = sizeof p;
    p.abi_version = MAKTABASAUTI_ABI_VERSION;
    maktabasauti_stream_info_t info = {};
    info.struct_size = sizeof info;
    maktabasauti_codec_t codec = {};
    codec.struct_size = sizeof codec;
    std::puts("PASS MaktabaSauti public headers: C++17");
    return (p.struct_size && info.struct_size && codec.struct_size) ? 0 : 1;
}
