// Fuzzes the PQ/OPQ quantizer file loader COMMON::IQuantizer::LoadIQuantizer (the
// QuantizerFilePath of an index, and the quantizer CLI's input), then encodes, decodes and
// compares a vector with the loaded codebooks.
#include "fuzz_common.h"
#include "inc/Core/Common/IQuantizer.h"
#include "inc/Helper/DiskIO.h"

#include <vector>

using namespace SPTAG;

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    sptag_fuzz::InstallNullLogger();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::vector<char> buf(data, data + size);
    std::shared_ptr<Helper::DiskIO> io(new Helper::SimpleBufferIO());
    if (!io->Initialize(buf.data(), std::ios::binary | std::ios::in, buf.size())) return 0;
    auto q = COMMON::IQuantizer::LoadIQuantizer(io);
    if (!q) return 0;
    SizeType codeSize = q->QuantizeSize();
    SizeType reconSize = q->ReconstructSize();
    if (codeSize <= 0 || reconSize <= 0 || codeSize > (1 << 20) || reconSize > (1 << 22)) return 0;
    std::vector<uint8_t> vec((size_t)reconSize, 0), code1((size_t)codeSize, 0), code2((size_t)codeSize, 0);
    q->QuantizeVector(vec.data(), code1.data(), false);
    q->ReconstructVector(code1.data(), vec.data());
    q->QuantizeVector(vec.data(), code2.data(), false);
    q->L2DistanceSDC(code1.data(), code2.data());
    q->CosineDistanceSDC(code1.data(), code2.data());
    return 0;
}
