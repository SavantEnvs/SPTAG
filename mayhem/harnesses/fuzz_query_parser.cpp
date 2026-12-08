// Fuzzes the text query syntax the SPTAG socket server and aggregator accept:
// Service::QueryParser::Parse ($option:value pairs, '|'-separated vector elements, #base64
// vectors), then decodes a base64 vector the way the server does.
#include "fuzz_common.h"
#include "inc/Helper/Base64Encode.h"
#include "inc/Server/QueryParser.h"

#include <vector>

using namespace SPTAG;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::string query((const char*)data, size);
    Service::QueryParser parser;
    if (parser.Parse(query, "|") != ErrorCode::Success) return 0;
    size_t total = 0;
    for (const char* e : parser.GetVectorElements()) total += strlen(e);
    for (const auto& opt : parser.GetOptions()) total += strlen(opt.first) + strlen(opt.second);
    const char* b64 = parser.GetVectorBase64();
    if (b64) {
        size_t inLen = parser.GetVectorBase64Length();
        std::vector<uint8_t> out(Helper::Base64::CapacityForDecode(inLen) + 1);
        size_t outLen = out.size();
        Helper::Base64::Decode(b64, inLen, out.data(), outLen);
    }
    (void)total;
    return 0;
}
