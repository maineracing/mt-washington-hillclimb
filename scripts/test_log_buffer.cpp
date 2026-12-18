#include "../unreal/CarSim/Source/CarSim/CarLogBuffer.h"
#include <algorithm>
#ifdef NDEBUG
#error Compile this test with assertions enabled
#endif
#include <cassert>
#include <future>
#include <thread>

using Bytes=std::vector<std::uint8_t>;

// In-memory handle that can fail after writing an arbitrary prefix.
struct File {
    Bytes data;
    std::size_t pos=0,limit=CarLog::FStream::Capacity;
    bool flushed=true;
    std::int64_t Size() const { return data.size(); }
    std::int64_t Tell() const { return pos; }
    bool Seek(std::int64_t offset) { pos=offset; return offset>=0 && pos<=data.size(); }
    bool Write(const std::uint8_t* src,std::size_t size) {
        assert(pos==data.size());
        const auto count=std::min(limit,size);
        data.insert(data.end(),src,src+count);
        pos+=count;
        return count==size;
    }
    bool Read(std::uint8_t* dst,std::size_t size) {
        if(pos+size>data.size())return false;
        std::memcpy(dst,data.data()+pos,size);
        pos+=size;
        return true;
    }
    bool Flush() const { return flushed; }
};

int main() {
    using CarLog::FStream;
    FStream stream;
    File file;
    auto open=[&]{return &file;};
    // Block the consumer after submission. Neither an in-flight batch nor
    // a queued batch frees capacity until its bytes have been confirmed.
    std::promise<void> started,resume;
    assert(stream.Reserve(3,true));
    std::thread worker([&]{
        stream.Append({'1',',','2'});
        assert(stream.Pump(0,false,[&]{
            started.set_value();
            resume.get_future().wait();
            return &file;
        }));
    });
    started.get_future().wait();
    assert(stream.MarkerSaving());
    assert(stream.Reserve(FStream::Capacity-3));
    assert(!stream.Reserve(2));
    assert(stream.Outstanding()==FStream::Capacity && stream.RejectedBytes==2);
    resume.set_value();
    worker.join();
    assert(!stream.MarkerSaving() && stream.Outstanding()==FStream::Capacity-3);
    assert(stream.Reserve(3,true));
    stream.Append(Bytes(FStream::Capacity-3,'a'));
    stream.Append({'3','4','\n'});
    file.limit=5001;
    assert(!stream.Pump(1,false,open));
    assert(!stream.Pump(1.1,false,[]{assert(false);return (File*)nullptr;}));
    assert(stream.MarkerSaving() && stream.Outstanding()==FStream::Capacity);
    file.limit=FStream::Capacity;
    file.flushed=false;
    assert(!stream.Pump(1.2,true,open));  // Force bypasses backoff.
    assert(file.data.size()==FStream::Capacity+3 && stream.MarkerSaving());
    file.flushed=true;
    assert(stream.Pump(2,false,open));
    assert(stream.Outstanding()==0 && !stream.MarkerSaving());
    Bytes expected={'1',',','2'};
    expected.resize(FStream::Capacity,'a');
    expected.insert(expected.end(),{'3','4','\n'});
    assert(file.data==expected);

    // A failure followed by more submissions preserves order. Reject an
    // alien prefix or external truncation rather than appending to it.
    FStream log;
    File disk;
    auto access=[&]{return &disk;};
    assert(log.Reserve(3));
    log.Append({'a','b','c'});
    assert(!log.Pump(1,false,[]{return (File*)nullptr;}));
    disk.limit=2;
    assert(!log.Pump(2,false,access));
    assert(log.Reserve(2,true));
    log.Append({'d','\n'});
    disk.data[1]='X';
    assert(!log.Pump(3,false,access) && disk.data.size()==2);
    disk.data[1]='b';
    disk.limit=10;
    assert(log.Pump(4,false,access));
    assert(disk.data==Bytes({'a','b','c','d','\n'}));
    disk.data.clear();
    assert(log.Reserve(1));
    log.Append({'e'});
    assert(!log.Pump(5,true,access) && disk.data.empty());
}
