// Generates the committed seed inputs for the index, blob, metadata and quantizer targets from
// tiny indexes built with SPTAG's own API (not part of build.sh; run once by hand, see README).
#include "inc/Core/Common/PQQuantizer.h"
#include "inc/Core/MetadataSet.h"
#include "inc/Core/VectorIndex.h"
#include "inc/Core/VectorSet.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

using namespace SPTAG;

static std::string ReadAll(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}
static void WriteAll(const std::string& p, const std::string& d) {
    std::ofstream f(p, std::ios::binary);
    f << d;
}
static void PutChunk(std::string& out, const std::string& d) {
    uint32_t n = (uint32_t)d.size();
    out.append((const char*)&n, 4);
    out += d;
}

int main(int argc, char** argv) {
    std::string out = argc > 1 ? argv[1] : ".";
    const int n = 24, m = 4;
    std::vector<float> vec;
    for (int i = 0; i < n; i++)
        for (int j = 0; j < m; j++) vec.push_back((float)((i * 7 + j * 3) % 11));
    std::vector<char> meta;
    std::vector<std::uint64_t> off;
    for (int i = 0; i < n; i++) {
        off.push_back(meta.size());
        std::string s = "v" + std::to_string(i);
        meta.insert(meta.end(), s.begin(), s.end());
    }
    off.push_back(meta.size());
    auto vs = std::make_shared<BasicVectorSet>(ByteArray((uint8_t*)vec.data(), vec.size() * 4, false),
                                               VectorValueType::Float, m, n);
    auto ms = std::make_shared<MemMetadataSet>(ByteArray((uint8_t*)meta.data(), meta.size(), false),
                                               ByteArray((uint8_t*)off.data(), off.size() * 8, false), n);
    for (auto algo : {IndexAlgoType::BKT, IndexAlgoType::KDT}) {
        std::string name = algo == IndexAlgoType::BKT ? "bkt" : "kdt";
        auto idx = VectorIndex::CreateInstance(algo, VectorValueType::Float);
        idx->SetParameter("DistCalcMethod", "L2");
        idx->SetParameter("NumberOfThreads", "1");
        if (idx->BuildIndex(vs, ms) != ErrorCode::Success) return 1;
        if (idx->SaveIndexToFile(out + "/fuzz_load_index_file/testsuite/" + name + ".idx") != ErrorCode::Success) return 2;
        std::string dir = out + "/tmp_" + name;
        if (idx->SaveIndex(dir) != ErrorCode::Success) return 3;
        // Blob framing for fuzz_load_index_blobs: config, then the index files and metadata.
        std::string blob;
        PutChunk(blob, ReadAll(dir + "/indexloader.ini"));
        auto files = idx->GetIndexFiles();
        for (auto& f : *files) PutChunk(blob, ReadAll(dir + "/" + f));
        PutChunk(blob, ReadAll(dir + "/metadata.bin"));
        PutChunk(blob, ReadAll(dir + "/metadataIndex.bin"));
        WriteAll(out + "/fuzz_load_index_blobs/testsuite/" + name + ".blobs", blob);
        if (algo == IndexAlgoType::BKT) {
            std::string idxPart = ReadAll(dir + "/metadataIndex.bin"), mt;
            uint32_t len = (uint32_t)idxPart.size();
            mt.append((const char*)&len, 4);
            mt += idxPart;
            mt += ReadAll(dir + "/metadata.bin");
            WriteAll(out + "/fuzz_metadata/testsuite/meta.bin", mt);
        }
    }
    // PQ quantizer: 2 subvectors of 2 dims, 4 centroids each.
    std::unique_ptr<float[]> cb(new float[2 * 4 * 2]);
    for (int i = 0; i < 16; i++) cb[i] = (float)i;
    COMMON::PQQuantizer<float> pq(2, 4, 2, false, std::move(cb), DistCalcMethod::L2);
    auto io = f_createIO();
    if (!io->Initialize((out + "/fuzz_quantizer/testsuite/pq.bin").c_str(), std::ios::binary | std::ios::out)) return 4;
    if (pq.SaveQuantizer(io) != ErrorCode::Success) return 5;
    io->ShutDown();
    return 0;
}
