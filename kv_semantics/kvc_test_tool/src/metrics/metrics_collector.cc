/**
 * MIT License
 *
 * Copyright (c) 2026 Huawei Technologies Co., Ltd. All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 * */

#include "metrics/metrics_collector.h"

namespace {

constexpr std::size_t kLatencySampleCapacityPerOp = 8192;

void AddCounter(std::atomic<std::uint64_t> &counter, std::uint64_t value)
{
    // 每个采集器只有所属 worker 写入，读者只有 load。
    counter.store(counter.load(std::memory_order_relaxed) + value, std::memory_order_relaxed);
}

}  // namespace

MetricsCollector::LatencyRecorder::LatencyRecorder()
{
    (void)LatencyBucketBoundsNs();
    for (std::size_t op = 0; op < kOpTypeCount; ++op) {
        count_[op].store(0, std::memory_order_relaxed);
        sumNs_[op].store(0, std::memory_order_relaxed);
        maxNs_[op].store(0, std::memory_order_relaxed);
        for (auto &bucket : buckets_[op]) { bucket.store(0, std::memory_order_relaxed); }
        samples_[op] = std::vector<std::atomic<std::uint64_t>>(kLatencySampleCapacityPerOp);
        for (auto &sample : samples_[op]) { sample.store(0, std::memory_order_relaxed); }
    }
}

void MetricsCollector::LatencyRecorder::Record(std::size_t op, std::uint64_t ns)
{
    const std::uint64_t count = count_[op].load(std::memory_order_relaxed);
    samples_[op][count % kLatencySampleCapacityPerOp].store(ns, std::memory_order_relaxed);
    AddCounter(buckets_[op][LatencyBucketIndex(ns)], 1);
    AddCounter(sumNs_[op], ns);
    if (ns > maxNs_[op].load(std::memory_order_relaxed)) {
        maxNs_[op].store(ns, std::memory_order_relaxed);
    }
    count_[op].store(count + 1, std::memory_order_release);
}

std::uint64_t MetricsCollector::LatencyRecorder::Count(std::size_t op) const
{
    return count_[op].load(std::memory_order_acquire);
}

std::uint64_t MetricsCollector::LatencyRecorder::SumNs(std::size_t op) const
{
    return sumNs_[op].load(std::memory_order_relaxed);
}

void MetricsCollector::LatencyRecorder::AppendSnapshot(LatencySnapshot &out,
                                                       bool includeSamples) const
{
    for (std::size_t op = 0; op < kOpTypeCount; ++op) {
        const std::uint64_t count = Count(op);
        out.countByOp[op] += count;
        out.sumNsByOp[op] += SumNs(op);
        out.maxNsByOp[op] = std::max(out.maxNsByOp[op], maxNs_[op].load(std::memory_order_relaxed));
        for (std::size_t b = 0; b < kLatencyBucketCount; ++b) {
            out.histogram.byOp[op][b] += buckets_[op][b].load(std::memory_order_relaxed);
        }
        if (!includeSamples || count == 0) { continue; }
        const auto size = std::min<std::uint64_t>(count, kLatencySampleCapacityPerOp);
        auto &samples = out.samplesNs[op];
        // 槽位可能在快照期间被新样本覆盖，原子读取保证无竞争及无撕裂值。
        for (std::uint64_t i = count - size; i < count; ++i) {
            samples.push_back(
                samples_[op][i % kLatencySampleCapacityPerOp].load(std::memory_order_relaxed));
        }
    }
}

MetricsCollector::MetricsCollector()
{
    latencies_[static_cast<std::size_t>(LatencyStage::E2E)] = std::make_unique<LatencyRecorder>();
    for (std::size_t op = 0; op < kOpTypeCount; ++op) {
        opsByOp_[op].store(0, std::memory_order_relaxed);
        bytesByOp_[op].store(0, std::memory_order_relaxed);
    }
}

void MetricsCollector::EnableLatencyBreakdown()
{
    latencies_[static_cast<std::size_t>(LatencyStage::SUBMIT)] =
        std::make_unique<LatencyRecorder>();
    latencies_[static_cast<std::size_t>(LatencyStage::WAIT)] = std::make_unique<LatencyRecorder>();
}

bool MetricsCollector::HasLatencyBreakdown() const
{
    return latencies_[static_cast<std::size_t>(LatencyStage::SUBMIT)] != nullptr;
}

void MetricsCollector::RecordStageLatency(OpType op, LatencyStage stage, std::int64_t latencyNs)
{
    auto &recorder = latencies_[static_cast<std::size_t>(stage)];
    if (recorder != nullptr) {
        recorder->Record(static_cast<std::size_t>(op), static_cast<std::uint64_t>(latencyNs));
    }
}

void MetricsCollector::RecordTask(OpType op, std::size_t entryCount, std::uint64_t bytes,
                                  bool taskCompleted, std::int64_t latencyNs)
{
    const std::size_t bucket = static_cast<std::size_t>(op);
    AddCounter(ops_, entryCount);
    AddCounter(bytes_, bytes);
    AddCounter(opsByOp_[bucket], entryCount);
    AddCounter(bytesByOp_[bucket], bytes);
    if (taskCompleted) { RecordStageLatency(op, LatencyStage::E2E, latencyNs); }
}

void MetricsCollector::RecordOutcome(std::size_t errors, std::size_t notFound)
{
    AddCounter(errors_, errors);
    AddCounter(notFound_, notFound);
}

MetricsTotals MetricsCollector::GetTotals() const
{
    MetricsTotals totals;
    totals.ops = ops_.load(std::memory_order_relaxed);
    totals.errors = errors_.load(std::memory_order_relaxed);
    totals.notFound = notFound_.load(std::memory_order_relaxed);
    totals.bytes = bytes_.load(std::memory_order_relaxed);
    const auto &e2e = latencies_[static_cast<std::size_t>(LatencyStage::E2E)];
    for (std::size_t op = 0; op < kOpTypeCount; ++op) {
        totals.opsByOp[op] = opsByOp_[op].load(std::memory_order_relaxed);
        totals.bytesByOp[op] = bytesByOp_[op].load(std::memory_order_relaxed);
        totals.tasksByOp[op] = e2e->Count(op);
        totals.latencyNsByOp[op] = e2e->SumNs(op);
        totals.tasks += totals.tasksByOp[op];
        totals.latencyNs += totals.latencyNsByOp[op];
    }
    return totals;
}

void MetricsCollector::AppendLatencySnapshot(LatencyStage stage, LatencySnapshot &out,
                                             bool includeSamples) const
{
    const auto &recorder = latencies_[static_cast<std::size_t>(stage)];
    if (recorder != nullptr) { recorder->AppendSnapshot(out, includeSamples); }
}
