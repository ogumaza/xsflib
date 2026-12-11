// SPDX-License-Identifier: MIT

// Progress lines by time as well as by count: ProgressTicker.

#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <functional>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

namespace xsflib::cli
{

// The longest time without a progress line that a tool's long steps allow by default.
inline constexpr std::chrono::seconds kProgressInterval{5};

// Keeps the progress lines of a long step coming while the step runs. The step prints its lines through Print or
// Report. When no line has come for `interval`, a thread of the ticker prints the line that `line()` gives. A line by
// time then shows that the tool is still at work, also while no job ends. The ticker stops when it's destroyed. With an
// interval of zero, or when its thread can't start, only the step's lines come.
class ProgressTicker
{
public:
    ProgressTicker(std::FILE* stream, std::chrono::steady_clock::duration interval, std::function<std::string()> line)
        : stream_(stream), interval_(interval), line_(std::move(line)), last_(std::chrono::steady_clock::now())
    {
        if (interval_ <= std::chrono::steady_clock::duration::zero())
        {
            return;
        }

        // If the thread can't start (the system is out of threads), the step's lines still come.
        try
        {
            thread_ = std::thread([this] { Run(); });
        }
        catch (const std::system_error&)
        {
        }
    }

    ProgressTicker(const ProgressTicker&) = delete;
    ProgressTicker& operator=(const ProgressTicker&) = delete;

    ~ProgressTicker()
    {
        {
            const std::lock_guard lock(mutex_);
            stopped_ = true;
        }

        wake_.notify_one();
        if (thread_.joinable())
        {
            thread_.join();
        }
    }

    // Prints `text` and a newline. The next line by time comes `interval` after it. Safe to call from several threads
    // at once.
    void Print(const std::string& text)
    {
        const auto print = [this, &text]
        {
            std::fprintf(stream_, "%s\n", text.c_str());
        };
        Report(print);
    }

    // Runs `report`, which prints lines of the step, such as the lines of a file that the step wrote. No line by time
    // comes among them, and the next one comes `interval` after them. Safe to call from several threads at once.
    void Report(const std::function<void()>& report)
    {
        const std::lock_guard lock(mutex_);
        report();
        last_ = std::chrono::steady_clock::now();
    }

private:
    // The ticker's thread: prints the line of `line_` whenever no line has come for `interval_`, until stopped.
    void Run()
    {
        std::unique_lock lock(mutex_);
        while (!stopped_)
        {
            const auto stopped = [this]
            {
                return stopped_;
            };
            if (wake_.wait_until(lock, last_ + interval_, stopped))
            {
                break;
            }

            // A line from Print or Report during the wait moves the time of the next line.
            if (std::chrono::steady_clock::now() >= last_ + interval_)
            {
                std::fprintf(stream_, "%s\n", line_().c_str());
                last_ = std::chrono::steady_clock::now();
            }
        }
    }

    std::FILE* stream_;
    std::chrono::steady_clock::duration interval_;
    std::function<std::string()> line_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::chrono::steady_clock::time_point last_; // the time of the last line, or of the start
    bool stopped_ = false;
    std::thread thread_;
};

} // namespace xsflib::cli
