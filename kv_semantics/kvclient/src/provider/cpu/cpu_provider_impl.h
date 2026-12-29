// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// SPDX-License-Identifier: MIT
#pragma once

// Host senders post commands and ring each affected QP once per group. CQ processing tracks
// local SQ completion independently of business results.

#include "kvclient/cpu_provider.h"
#include "kvclient/wire.h"
#include <deque>

namespace kvclient {

struct CpuProviderImpl {
    struct Connection;

    std::unordered_map<ConnectionId, std::shared_ptr<Connection>> conns;
    std::vector<std::size_t> workerToSender;
    // Each SGE identifies its own connection and QP within the sealed group.
    std::vector<std::deque<SealedGroup>> sendTaskQueue;
    BufferLayout layout;

    // Consume assigned Workers in ring order. Post each group, make the SQ writes visible,
    // then ring each affected QP once. Advance head when the group can be reused.
    void SenderLooper(std::size_t sender);

    // Poll the QPs for one Worker, reclaim hardware SQ entries and report CQE failures.
    // A local completion does not settle a business command.
    void CQELooper(WorkerId);

    // Schedule the underlying QP error transition for the specified path.
    Status EnqueueQPError(PathId);

    // Build and post one SQ entry with the original response address. On insertion failure
    // the sender reports the failure directly to that slot.
    Status PostSQE(PathId, const SGEBuffer&, std::uint64_t responseAddress);

    // Notify the device that the selected QP has new entries after the group barrier.
    Status RingDoorbell(PathId);

    // Write the confirmed error to the command slot in the paired response group.
    void WriteFailure(WRGroupId wrGroup, SlotId, StatusCode);
};

}  // namespace kvclient
