#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

namespace CarLog
{
    // Game-thread only. One stream per session file, independent of the
    // lifetime of the physics producer. Count bytes after UTF-8 encoding.
    struct FStream
    {
        static constexpr std::size_t Capacity=4*1024*1024;
        std::vector<std::uint8_t> Pending;
        std::int64_t Committed=0;
        std::int64_t Attempted=0;
        std::uint64_t RejectedBytes=0;
        double RetryAt=0.;

        bool Queue(const std::uint8_t* Bytes, std::size_t Count)
        {
            // Reject a complete batch, never half a CSV row or JSON object.
            if (Count>Capacity-Pending.size()) {
                RejectedBytes+=Count;
                return false;
            }
            if (Count) Pending.insert(Pending.end(),Bytes,Bytes+Count);
            return true;
        }

        template<class OpenFile>
        bool Pump(double Now, bool Force, const OpenFile& Open)
        {
            if (Pending.empty()) return true;
            if (!Force && Now<RetryAt) return false;
            RetryAt=Now+.5;
            auto File=Open();
            if (!File) return false;

            // A failed write or flush can leave an arbitrary prefix on disk.
            // Resume only when that complete prefix belongs to our last try.
            const auto Size=File->Size();
            if (Size<Committed || Size-Committed>Attempted) return false;
            const std::int64_t Existing=Size-Committed;
            if (Existing) {
                if (!File->Seek(Committed)) return false;
                std::uint8_t Chunk[4096];
                for (std::int64_t Offset=0; Offset<Existing;) {
                    const auto Left=Existing-Offset;
                    const auto Count=Left>4096 ? 4096 : Left;
                    if (!File->Read(Chunk,Count) || std::memcmp(Chunk,Pending.data()+Offset,Count)) return false;
                    Offset+=Count;
                }
            }
            if (!File->Seek(Size)) return false;
            Attempted=static_cast<std::int64_t>(Pending.size());
            if (Existing<Attempted && !File->Write(Pending.data()+Existing,Attempted-Existing)) return false;
            if (File->Tell()!=Committed+Attempted || !File->Flush()) return false;
            Committed+=Attempted;
            Attempted=0;
            Pending.clear();
            RetryAt=0.;
            return true;
        }
    };
}
