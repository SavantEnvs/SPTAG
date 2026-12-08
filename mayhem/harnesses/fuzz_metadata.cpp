// Fuzzes the metadata loader MemMetadataSet(metain, metaindexin, ...) (an index's
// metadata.bin + metadataIndex.bin) and MetadataSet::GetMetadataOffsets.
// Input: u32 length of the metadata-index part, the index part, then the metadata content.
#include "fuzz_common.h"
#include "inc/Core/MetadataSet.h"
#include "inc/Helper/DiskIO.h"

#include <vector>

using namespace SPTAG;

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    sptag_fuzz::InstallNullLogger();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 4) return -1;
    uint32_t idxLen;
    memcpy(&idxLen, data, 4);
    data += 4;
    size -= 4;
    if (idxLen > size) idxLen = (uint32_t)size;
    std::vector<char> idxBuf(data, data + idxLen), metaBuf(data + idxLen, data + size);

    std::shared_ptr<Helper::DiskIO> metaIndex(new Helper::SimpleBufferIO());
    std::shared_ptr<Helper::DiskIO> meta(new Helper::SimpleBufferIO());
    metaIndex->Initialize(idxBuf.data(), std::ios::binary | std::ios::in, idxBuf.size());
    meta->Initialize(metaBuf.data(), std::ios::binary | std::ios::in, metaBuf.size());
    // The DiskIO constructor rejects a file it cannot load by throwing
    // std::runtime_error("Cannot read MemMetadataSet") (MetadataSet.cpp, after Init fails);
    // that is the library's error contract, so the harness catches it like a caller would.
    try {
        MemMetadataSet set(meta, metaIndex, 1024 * 1024, MaxSize, 10);
        if (set.Available()) {
            for (SizeType i = 0; i < set.Count() && i < 256; i++) {
                // GetMetadataCopy copies the record out of the loaded content, as
                // search-with-metadata does for results.
                ByteArray m = set.GetMetadataCopy(i);
                (void)m;
            }
        }
    } catch (const std::runtime_error&) {
    }

    // Offsets of '\n'-separated records in the raw content, as the text readers compute them.
    std::vector<uint64_t> offsets(65, 0);
    MetadataSet::GetMetadataOffsets((const uint8_t*)metaBuf.data(), metaBuf.size(), offsets.data(), offsets.size());
    return 0;
}
