// Fuzzes SPTAG's single-file index format: VectorIndex::LoadIndexFromFile (INI config, BKT/KDT
// trees, neighborhood graph, dataset, deleted-ID set, metadata), then searches and refines the
// saves it back (SaveIndexToFile runs RefineIndex, the code upstream hardened in 0341c33e,
// whenever the loaded index has deleted vectors).
// The in-memory RefineIndex(newIndex) overload is not called: it throws std::length_error on
// every index upstream itself builds and saves (Dataset::Refine sizes the copy from the loaded
// capacity), so it would stop every input at the same place.
#include "fuzz_common.h"
#include "inc/Core/SearchQuery.h"
#include "inc/Core/VectorIndex.h"

#include <vector>

using namespace SPTAG;

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    sptag_fuzz::InstallNullLogger();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::string path = sptag_fuzz::WriteTemp(data, size, "index");
    if (path.empty()) return 0;
    std::shared_ptr<VectorIndex> index;
    ErrorCode ret = VectorIndex::LoadIndexFromFile(path, index);
    unlink(path.c_str());
    if (ret != ErrorCode::Success || !index) return 0;

    DimensionType dim = index->GetFeatureDim();
    // A query is one vector of the index's own dimension; 4 bytes covers the widest value type.
    if (dim > 0 && dim <= (1 << 16) && index->GetNumSamples() > 0) {
        std::vector<uint8_t> query((size_t)dim * 4, 1);
        QueryResult res(query.data(), 5, true);
        index->SearchIndex(res);
        std::string out = sptag_fuzz::WriteTemp(nullptr, 0, "saved");
        if (!out.empty()) {
            index->SaveIndexToFile(out);
            unlink(out.c_str());
        }
    }
    return 0;
}
