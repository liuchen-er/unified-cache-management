#!/usr/bin/env bash
# Build kvcTestTool together with the KVClient SDK.
if [ -z "${BASH_VERSION:-}" ]; then
    echo "Please run: bash $0" >&2
    exit 2
fi

set -euo pipefail
tool_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
mode=cpu
build_type=release
while [ "$#" -gt 0 ]; do
    case "$1" in
        --mode|--build-type)
            if [ "$#" -lt 2 ]; then
                echo "Missing value for $1" >&2
                exit 2
            fi
            if [ "$1" = --mode ]; then
                mode="$2"
            else
                build_type="$2"
            fi
            shift 2
            ;;
        --mode=*) mode="${1#*=}"; shift ;;
        --build-type=*) build_type="${1#*=}"; shift ;;
        *)
            echo "Usage: bash $0 [--mode cpu|cpu-roce] [--build-type release|debug]" >&2
            exit 2
            ;;
    esac
done

case "${mode,,}" in
    cpu) enable_roce=OFF ;;
    cpu-roce) enable_roce=ON ;;
    npu)
        echo "kvcTestTool does not support the NIDS/NPU mode; use cpu or cpu-roce" >&2
        exit 2
        ;;
    *) echo "Unknown mode: ${mode}" >&2; exit 2 ;;
esac

case "${build_type,,}" in
    debug) build_type=Debug ;;
    release) build_type=Release ;;
    *) echo "Unknown build type: ${build_type}" >&2; exit 2 ;;
esac

cmake -S "${tool_root}" -B "${tool_root}/build" \
    -DCMAKE_BUILD_TYPE="${build_type}" -DKVCLIENT_ENABLE_CPU_ROCE="${enable_roce}" \
    -DKVC_TT_ENABLE_ASCEND=OFF
cmake --build "${tool_root}/build" --target kvcTestTool -j6
echo "Built ${tool_root}/build/kvcTestTool"
