# 指标可视化（Prometheus / Grafana）

测试工具内置 Prometheus 抓取端点（纯 POSIX socket 手写 exposition format，无第三方依赖）：conf 开启
`metrics_exporter = on`（缺省端口 `metrics_exporter_port = 9450`）后，`GET /metrics` 返回下列指标文本。
指标由 `src/metrics/` 模块产出：执行器埋点（`MetricsCollector`）→ 聚合编排（`MetricsManager`）→ 文本渲染
（`MetricsExporter`）。

kv client conf 配置了 `client.clientId` 时，全部指标行统一追加 `client_id` 标签（多实例不同端口、同一
Prometheus job 抓取时据此区分实例，Grafana 大盘实例变量即取此值；未配置时输出不带该标签）。

## 指标清单

| 指标名 | 类型 | 标签 | 口径 |
|---|---|---|---|
| `kvc_tt_io_duration_seconds` | summary | `op`、`quantile`（0.5/0.9/0.95/0.99/0.999/0.9999/0.99999/1） | 任务级端到端时延（异步接口入口至 Wait 返回，秒）；分位取每 worker 每接口最近 8192 个纳秒样本，quantile=1 为滚动最大值 |
| `kvc_tt_io_duration_seconds_sum` / `_count` | summary | `op` | 分接口时延累计（秒）/ 任务数；`rate(_sum)/rate(_count)` 得窗口 avg |
| `kvc_tt_io_duration_full_seconds` | histogram | `op`、`le` | 全程累计端到端直方图（纳秒分桶，含 `_bucket/_sum/_count`）；`histogram_quantile` 估计任意分位，`_sum/_count` 得全程 avg |
| `kvc_tt_io_duration_max_seconds` | gauge | `op` | E2E 全程实际最大任务延迟 |
| `kvc_tt_api_duration_seconds` | summary | `op`、`stage`、`quantile` | Submit、Wait 各自调用往返的滚动分位及 `_sum/_count`，纳秒计时，含失败返回；仅分段开关开启时导出 |
| `kvc_tt_api_duration_full_seconds` | histogram | `op`、`stage`、`le` | Submit、Wait 全程累计直方图，桶内分位估计；仅分段开关开启时导出 |
| `kvc_tt_api_duration_max_seconds` | gauge | `op`、`stage` | Submit、Wait 全程实际最大调用延迟；仅分段开关开启时导出 |
| `kvc_tt_ops_total` | counter | `op` | key 级操作数（全量口径：含未命中与失败 entry） |
| `kvc_tt_io_bytes_total` | counter | `op` | value 载荷字节（成功 entry 口径；exist/delete 无载荷恒 0） |
| `kvc_tt_errors_total` | counter | - | 失败操作数（提交/等待失败与 entry 级错误，不含 NOT_FOUND 观察） |
| `kvc_tt_notfound_total` | counter | - | NOT_FOUND 观察计数（get/delete 打不存在 key 的正常观察，非失败） |
| `kvc_tt_uptime_seconds` | gauge | - | 运行时长（调度器启动起，秒） |

`op` 标签取值：`exist` / `put` / `get` / `delete`。

## 分段延迟

```ini
metrics_latency_breakdown = on
```

每次实际调用采集一个任务级样本，与 batch 内的 key 数无关。

| 阶段 | 计时范围 |
|---|---|
| Submit（`stage="submit"`） | QueryAsync / StoreAsync / LoadAsync / DeleteAsync 的入口至返回 |
| Wait（`stage="wait"`） | Wait 的入口至返回，含超时等错误返回 |
| E2E（已有 IO duration 指标） | 异步接口入口至 Wait 返回任务结果，含 Submit 后在飞等待及 Wait；NOT_FOUND 等数据结果计入，未取得任务结果的提交/等待失败不计入 |

四个时间点均使用单调时钟，纳秒存储，Prometheus 按秒导出。每个 worker 独立预分配样本和直方图，
原子写入，无指标互斥锁；运行中快照允许被新样本覆盖，最终汇总在 worker 退出后读取累计数据。
周期统计及抓取时每组滚动样本只排序一次。关闭分段开关（缺省 off）时避免额外两次读时钟、分段样本分配和更新，
现有端到端指标始终有效。直方图分位为桶内插值估计，滚动分位直接取有序纳秒样本。
周期日志和 summary 的 quantile=1（Prometheus 新版本可能显示为 1.0）为滚动样本最大值；Run summary 和 max gauge 为全程实际最大值（直接累计）。全程直方图分位估计受实际最大值约束。

## Prometheus 抓取配置

```yaml
scrape_configs:
  - job_name: kvc-tt
    scrape_interval: 15s   # 分位为滚动样本近似，建议 ≤15s 粒度
    static_configs:
      - targets: ['<kvc-tt 主机>:9450', '<kvc-tt 主机>:9451', '<kvc-tt 主机>:9452', '<kvc-tt 主机>:9453', '<kvc-tt 主机>:9454', '<kvc-tt 主机>:9455', '<kvc-tt 主机>:9456', '<kvc-tt 主机>:9457']
    metrics_path: /metrics
```

多实例建议使用 9450–9457 端口，实例 i 配置 9450+i，并为各实例配置不同 client_id。各实例 conf 配不同 `metrics_exporter_port`，同一 job 多 target 抓取即可（client_id 标签区分）。

## Grafana 接入

1. 添加 Prometheus 数据源（指向上方 server）；
2. Dashboards → Import，上传本目录 `grafana/kvc_tt_dashboard.json`，选择数据源即可。

面板覆盖（v10）按 IOPS、value 吞吐、错误与未命中速率、延迟排序。延迟组先显示独立 E2E P99 和 P50 面板，随后显示 E2E 窗口直方图分位与累计平均值、最大值，以及各接口三阶段延迟面板。
全部图例带 Last/Max/Min/Avg 统计列，按 Last 非空值降序排列，实例经 `client_id` 变量筛选。

顶部 `Latency statistics` 支持多选 P50、P90、P95、P99、P99.9、P99.99、P99.999、avg 和 max，默认显示 P99、avg、max，选择 All 显示全部。各接口的 max 使用滚动样本，E2E 总览使用全程实际最大值。选择同时应用于延迟总览和 put/get/delete/exist 面板，独立 P99/P50 面板保持固定分位。`Latency stage` 多选 E2E、Submit、Wait，控制四个分接口面板，默认 All。关闭分段采集时仅有 E2E 数据。
