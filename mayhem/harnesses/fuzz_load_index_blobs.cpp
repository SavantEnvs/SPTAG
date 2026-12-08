// Fuzzes the in-memory index loader VectorIndex::LoadIndex(config, blobs, index), the API the
// language wrappers use to load an index from buffers (Dataset/tree/graph/quantizer/metadata
// loaders read straight from each blob).
// Input framing: u32 config length, config text, then repeated {u32 length, blob bytes}. Each
// blob is copied to its own exact-size heap buffer.
#include "fuzz_common.h"
#include "inc/Core/SearchQuery.h"
#include "inc/Core/VectorIndex.h"

#include <vector>

using namespace SPTAG;

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    sptag_fuzz::InstallNullLogger();
    return 0;
}

static bool TakeChunk(const uint8_t*& p, size_t& left, const uint8_t*& out, size_t& outLen) {
    if (left < 4) return false;
    uint32_t n;
    memcpy(&n, p, 4);
    p += 4;
    left -= 4;
    if (n > left) n = (uint32_t)left;
    out = p;
    outLen = n;
    p += n;
    left -= n;
    return true;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const uint8_t* p = data;
    size_t left = size;
    const uint8_t* cfg;
    size_t cfgLen;
    if (!TakeChunk(p, left, cfg, cfgLen)) return -1;
    std::string config((const char*)cfg, cfgLen);
    std::vector<ByteArray> blobs;
    const uint8_t* b;
    size_t bLen;
    while (blobs.size() < 16 && TakeChunk(p, left, b, bLen)) blobs.push_back(sptag_fuzz::ExactCopy(b, bLen));

    std::shared_ptr<VectorIndex> index;
    if (VectorIndex::LoadIndex(config, blobs, index) != ErrorCode::Success || !index) return 0;
    DimensionType dim = index->GetFeatureDim();
    if (dim > 0 && dim <= (1 << 16) && index->GetNumSamples() > 0) {
        std::vector<uint8_t> query((size_t)dim * 4, 1);
        QueryResult res(query.data(), 5, true);
        index->SearchIndex(res);
    }
    return 0;
}
