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
#ifndef KVCLIENT_LOGGER_H
#define KVCLIENT_LOGGER_H

#include <fmt/chrono.h>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <string>
#include <unordered_map>
#include <utility>
#include "kv_types.h"

namespace kvclient::logger {

enum class Level { DEBUG, INFO, WARN, ERROR, CRITICAL };
struct SourceLocation {
    const char* file = "";
    const char* func = "";
    int line = 0;
};

void Log(Level lv, std::string file, std::string func, int line, std::string msg);
void LogRateLimit(Level lv, std::string file, std::string func, int line, std::string msg);

template <typename... Args>
void Log(Level lv, const SourceLocation& loc, fmt::format_string<Args...> fmt, Args&&... args)
{
    std::string msg = fmt::format(fmt, std::forward<Args>(args)...);
    Log(lv, std::string(loc.file), std::string(loc.func), loc.line, std::move(msg));
}

template <typename... Args>
void LogRateLimit(Level lv, const SourceLocation& loc, fmt::format_string<Args...> fmt,
                  Args&&... args)
{
    std::string msg = fmt::format(fmt, std::forward<Args>(args)...);
    LogRateLimit(lv, std::string(loc.file), std::string(loc.func), loc.line, std::move(msg));
}

// Invalid log.* values return INVALID_ARGUMENT. A failed setup returns INTERNAL_ERROR.
// The first configured client owns the process-wide KVClient logger.
kv::Status ApplyConfig(const std::unordered_map<std::string, std::string>& attrs,
                       const std::string& clientId);
void Flush();
bool isEnabledFor(Level lv);

}  // namespace kvclient::logger
#define KVCLIENT_SOURCE_LOCATION {__FILE__, __FUNCTION__, __LINE__}
#define KVCLIENT_LOG_UNLIMITED(lv, fmt, ...) \
    kvclient::logger::Log(lv, KVCLIENT_SOURCE_LOCATION, FMT_STRING(fmt), ##__VA_ARGS__)
#define KVCLIENT_LOG(lv, fmt, ...) \
    kvclient::logger::LogRateLimit(lv, KVCLIENT_SOURCE_LOCATION, FMT_STRING(fmt), ##__VA_ARGS__)
#define KVCLIENT_DEBUG_UNLIMITED(fmt, ...) \
    KVCLIENT_LOG_UNLIMITED(kvclient::logger::Level::DEBUG, fmt, ##__VA_ARGS__)
#define KVCLIENT_INFO_UNLIMITED(fmt, ...) \
    KVCLIENT_LOG_UNLIMITED(kvclient::logger::Level::INFO, fmt, ##__VA_ARGS__)
#define KVCLIENT_WARN_UNLIMITED(fmt, ...) \
    KVCLIENT_LOG_UNLIMITED(kvclient::logger::Level::WARN, fmt, ##__VA_ARGS__)
#define KVCLIENT_ERROR_UNLIMITED(fmt, ...) \
    KVCLIENT_LOG_UNLIMITED(kvclient::logger::Level::ERROR, fmt, ##__VA_ARGS__)
#define KVCLIENT_DEBUG(fmt, ...) KVCLIENT_LOG(kvclient::logger::Level::DEBUG, fmt, ##__VA_ARGS__)
#define KVCLIENT_INFO(fmt, ...) KVCLIENT_LOG(kvclient::logger::Level::INFO, fmt, ##__VA_ARGS__)
#define KVCLIENT_WARN(fmt, ...) KVCLIENT_LOG(kvclient::logger::Level::WARN, fmt, ##__VA_ARGS__)
#define KVCLIENT_ERROR(fmt, ...) KVCLIENT_LOG(kvclient::logger::Level::ERROR, fmt, ##__VA_ARGS__)
#endif
