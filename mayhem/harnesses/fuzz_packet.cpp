// Fuzzes the binary wire format of the SPTAG socket server/client and the request path the
// server runs on it: Socket::PacketHeader (16-byte header) and the bodies it carries.
//  - SearchRequest: RemoteQuery::Read (SearchService::SearchHanlder), then the query string goes
//    through Service::SearchExecutionContext the way SearchExecutor::Execute does: ParseQuery
//    (QueryParser with the service's default "|" separator), ExtractOption, ExtractVector.
//  - SearchResponse: RemoteSearchResult::Read (client/aggregator side).
//  Each parsed object is then re-serialized (EstimateBufferSize + Write into an exact-size heap
//  buffer, as SearchService::SearchHanlderCallback does for responses), and the header is written
//  back with PacketHeader::WriteBuffer.
// Input: a 16-byte header followed by the body. The connection reads exactly the header's
// BodyLength bytes before parsing (Socket/Connection.cpp), so inputs whose body size differs
// from BodyLength are rejected; the body is copied to an exact-size heap buffer.
#include "fuzz_common.h"
#include "inc/Helper/CommonHelper.h"
#include "inc/Server/SearchExecutionContext.h"
#include "inc/Server/ServiceSettings.h"
#include "inc/Socket/Packet.h"
#include "inc/Socket/RemoteSearchQuery.h"

#include <memory>

using namespace SPTAG;

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    sptag_fuzz::InstallNullLogger();
    return 0;
}

template <typename T>
static void Reserialize(const T& obj) {
    size_t n = obj.EstimateBufferSize();
    std::unique_ptr<uint8_t[]> out(new uint8_t[n ? n : 1]);
    obj.Write(out.get());
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < Socket::PacketHeader::c_bufferSize) return -1;
    Socket::PacketHeader header;
    header.ReadBuffer(data);
    size_t bodyLen = size - Socket::PacketHeader::c_bufferSize;
    if (header.m_bodyLength != bodyLen) return -1;
    std::unique_ptr<uint8_t[]> body(new uint8_t[bodyLen ? bodyLen : 1]);
    memcpy(body.get(), data + Socket::PacketHeader::c_bufferSize, bodyLen);

    uint8_t hdrOut[Socket::PacketHeader::c_bufferSize];
    header.WriteBuffer(hdrOut);

    if (header.m_packetType == Socket::PacketType::SearchRequest) {
        Socket::RemoteQuery q;
        if (q.Read(body.get()) == nullptr) return 0;  // version mismatch: the server drops it
        Reserialize(q);
        // A fresh ServiceSettings per input: the server's defaults ("|" separator, 10 results).
        auto settings = std::make_shared<Service::ServiceSettings>();
        Service::SearchExecutionContext ctx(settings);
        if (ctx.ParseQuery(q.m_queryString) != ErrorCode::Success) return 0;
        ctx.ExtractOption();
        // SearchExecutor::Execute extracts the vector as the selected index's value type; with no
        // index loaded, the input picks it through $datatype (Float when absent or unknown).
        VectorValueType vt = VectorValueType::Float;
        for (const auto& opt : ctx.GetOptions()) {
            if (Helper::StrUtils::StrEqualIgnoreCase(opt.first, "datatype"))
                Helper::Convert::ConvertStringTo<VectorValueType>(opt.second, vt);
        }
        if (vt == VectorValueType::Undefined) vt = VectorValueType::Float;
        if (ctx.ExtractVector(vt) == ErrorCode::Success) {
            const ByteArray& v = ctx.GetVector();
            volatile size_t sink = v.Length() + (size_t)ctx.GetVectorDimension();
            (void)sink;
        }
    } else if (header.m_packetType == Socket::PacketType::SearchResponse) {
        Socket::RemoteSearchResult r;
        if (r.Read(body.get()) == nullptr) return 0;
        Reserialize(r);
    }
    return 0;
}
