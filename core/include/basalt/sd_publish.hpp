#pragma once

#include "basalt/card.hpp"
#include <algorithm>
#include <cstring>

// Explicit create-and-publish protocol for a new file, using an exclusive
// create and a no-replace FAT rename supplied by the backend. Never opens,
// deletes, truncates or replaces another file; no automatic recovery of TMPs.
// A loss of power can still damage FAT metadata. In particular a successful
// result is an observation at the time of the verification, not a guarantee
// of hardware durability.
namespace basalt {
// Backend supplies an exclusive create, actual sync/close and read-only reopen.
// No retries after a short write or ambiguous failure. All acquired handles
// are closed even after failures, and temporary read-back bytes are wiped.
template<class Io>
Card::Error create_verified_exclusive(Io &io, const char *path, std::string_view text) noexcept {
    using Error=Card::Error;
    if (text.size()>Card::editor_limit) return Error::too_large;
    Error error=Error::write_io;
    const int fd=io.open_exclusive(path,error);
    if (fd<0) return error==Error::none ? Error::write_io : error;
    bool ok=text.empty() || io.write(fd,text.data(),text.size())==static_cast<std::ptrdiff_t>(text.size());
    if (ok) ok=io.sync(fd);
    if (!io.close(fd)) ok=false;
    if (!ok) return Error::write_io;
    const int verify=io.open_read(path);
    if (verify<0) return Error::write_io;
    std::array<char,128> buffer{};
    for (std::size_t offset=0; offset<text.size() && ok;) {
        const auto n=std::min(buffer.size(),text.size()-offset);
        ok=io.read(verify,buffer.data(),n)==static_cast<std::ptrdiff_t>(n) &&
            std::memcmp(buffer.data(),text.data()+offset,n)==0;
        offset+=n;
    }
    if (ok) ok=io.read(verify,buffer.data(),1)==0;
    if (!io.close(verify)) ok=false;
    volatile char *wipe=buffer.data();
    for (std::size_t i=0;i<buffer.size();++i) wipe[i]=0;
    return ok ? Error::none : Error::write_io;
}

template<class Io>
Card::Error publish_new_text(Io &io, Card::CopyKind kind, std::string_view text,
                             Card::CopyNumber &number) noexcept {
    using Error = Card::Error;
    number = 0;
    if (text.size()>Card::editor_limit) return Error::too_large;
    for (Card::CopyNumber candidate=1; candidate<=Card::copy_limit; ++candidate) {
        const auto final=Card::copy_path(kind,candidate);
        const auto temp=Card::copy_path(kind,candidate,true);
        if (!final[0] || !temp[0]) return Error::invalid;
        Card::Info info{};
        const auto existing=io.stat(final.data(),info);
        if (existing==Error::none) continue;
        if (existing!=Error::absent) return existing;
        const auto pending=io.stat(temp.data(),info);
        if (pending==Error::none) continue;
        if (pending!=Error::absent) return pending;
        const auto written=io.create_verified(temp.data(),text);
        if (written==Error::exists) continue;
        if (written!=Error::none) return written;
        const auto renamed=io.rename_new(temp.data(),final.data());
        if (renamed!=Error::none) return renamed;
        if (io.stat(final.data(),info)!=Error::none || info.directory || info.bytes!=text.size())
            return Error::write_io;
        number=candidate;
        return Error::none;
    }
    return Error::full;
}
} // namespace basalt
