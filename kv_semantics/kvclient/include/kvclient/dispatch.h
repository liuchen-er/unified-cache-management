// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// SPDX-License-Identifier: MIT
#pragma once

// Worker submits logical batches to SendPipeline. SendPipeline pairs slots and records each
// command. WriteRspLooper uses the response bindings to settle it.

#include "kvclient/tasks.h"
#include "kvclient/transport_provider.h"

namespace kvclient {

// One command can combine IOs from multiple Tasks with the same Node, operation, KVNS and
// compatible command options. realIoNum is the actual count after batching.
struct SubBatch {
    PathRequest request;
    KvnsId kvns;
    QueryMode queryMode{QueryMode::PREFIX};  // Applies only to queries.
    Range<const ResolvedIo> io;  // Worker-owned through SubmitBatch.
    std::size_t realIoNum;
};

// A partial allocation charges only the returned pairs. Exhaustion can trigger a nonempty flush.
struct Allocation {
    Status status;
    std::size_t allocated;  // Actual contiguous slots and WQEs charged.
    bool exhaustedWqe;
};
struct WriteRsp;

// NextWRGroup lends one response group to its scanner until ReleaseWRGroup.
class ResponseView final {
public:
    WRGroupId Id() const noexcept { return id_; }
    std::size_t SlotCount() const noexcept;
    std::size_t ResponseCount() const noexcept;
    TimePoint SendTime() const noexcept;
    bool IsProcessed(SlotId) const noexcept;

    // Read the original path even when the response is IN_PROGRESS, for timeout handling.
    // OK means a normal or error response was decoded. KeepAlive needs no result entries.
    Status ReadResponse(SlotId, PathId& path, std::size_t& ioNum, Range<IoResult> results) const;
    // Mark the slot after settlement and increment the response count only once.
    void MarkProcessed(SlotId) noexcept;

private:
    friend class BufferManager;
    WRGroupId id_{};
    std::byte* meta_{};
    const WriteRsp* slots_{};
};

}  // namespace kvclient
