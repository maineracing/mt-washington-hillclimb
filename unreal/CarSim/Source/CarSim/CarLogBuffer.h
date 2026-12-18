#pragma once

#include <atomic>
#include <cstdint>
#include <utility>
#include <cstring>
#include <vector>

namespace CarLog
{
    // Single producer, serialized consumer. Submitted counts accepted UTF-8
    // bytes, including tasks waiting to start and any unconfirmed file prefix.
    struct FStream
    {
        static constexpr std::size_t Capacity=4*1024*1024;
        std::vector<std::uint8_t> Pending;
        std::atomic<std::int64_t> Committed{0};
        std::int64_t Submitted=0;
        std::int64_t MarkerEnd=0;
        std::int64_t Attempted=0;
        std::uint64_t RejectedBytes=0;
        double RetryAt=0.;

        // Producer only. The consumer publishes progress after a successful flush.
        std::int64_t Outstanding() const { return Submitted-Committed.load(); }
        bool MarkerSaving() const { return MarkerEnd>Committed.load(); }

        bool Reserve(std::size_t Count, bool Marker=false)
        {
            // Reject a complete batch, never half a CSV row or JSON object.
            if (Count>Capacity-std::size_t(Outstanding())) {
                RejectedBytes+=Count;
                return false;
            }
            Submitted+=Count;
            if (Marker) MarkerEnd=Submitted;
            return true;
        }

        // Consumer only. A failed batch stays ahead of later data on retry.
        void Append(std::vector<std::uint8_t>&& Bytes)
        {
            if (Pending.empty()) Pending=std::move(Bytes);
            else Pending.insert(Pending.end(),Bytes.begin(),Bytes.end());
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
            const auto OffsetOnDisk=Committed.load();
            if (Size<OffsetOnDisk || Size-OffsetOnDisk>Attempted) return false;
            const std::int64_t Existing=Size-OffsetOnDisk;
            if (Existing) {
                if (!File->Seek(OffsetOnDisk)) return false;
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
            if (File->Tell()!=OffsetOnDisk+Attempted || !File->Flush()) return false;
            Committed.fetch_add(Attempted);
            Attempted=0;
            Pending.clear();
            RetryAt=0.;
            return true;
        }
    };
}
