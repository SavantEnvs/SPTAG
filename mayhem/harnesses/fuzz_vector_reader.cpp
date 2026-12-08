// Fuzzes the vector-file readers behind the indexbuilder/indexsearcher/quantizer CLIs:
// Helper::VectorSetReader::CreateInstance(options)->LoadFile (DefaultReader, XvecReader,
// TxtReader), then GetVectorSet/GetMetadataSet.
// Input: byte 0 picks the file type (DEFAULT/XVEC/TXT), byte 1 the value type, byte 2 the
// dimension (1..256); the rest is the file content.
#include "fuzz_common.h"
#include "inc/Core/MetadataSet.h"
#include "inc/Core/VectorSet.h"
#include "inc/Helper/VectorSetReader.h"

using namespace SPTAG;

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    sptag_fuzz::InstallNullLogger();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 3) return -1;
    VectorFileType fileType = (VectorFileType)(data[0] % 3);
    VectorValueType valueType = (VectorValueType)(data[1] % 4);
    DimensionType dim = (DimensionType)data[2] + 1;
    std::string path = sptag_fuzz::WriteTemp(data + 3, size - 3, "vectors");
    if (path.empty()) return 0;

    auto options = std::make_shared<Helper::ReaderOptions>(valueType, dim, fileType, "|", 1);
    auto reader = Helper::VectorSetReader::CreateInstance(options);
    if (reader && reader->LoadFile(path) == ErrorCode::Success) {
        auto vectors = reader->GetVectorSet();
        if (vectors && vectors->Count() > 0) {
            // GetVector is m_data.Data() + offset: null when a reader reports vectors over an
            // empty buffer. Only touch bytes the set actually holds.
            const uint8_t* v = (const uint8_t*)vectors->GetVector(vectors->Count() - 1);
            if (v) {
                volatile uint8_t sink = *v;
                (void)sink;
            }
        }
        auto meta = reader->GetMetadataSet();
        if (meta) {
            for (SizeType i = 0; i < meta->Count() && i < 64; i++) meta->GetMetadataCopy(i);
        }
    }
    unlink(path.c_str());
    return 0;
}
