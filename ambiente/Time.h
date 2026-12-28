#ifndef __TIME_H
#define __TIME_H

#include <chrono>
#include <ctime>

#include <iostream>
#include <iomanip>
#include <mutex>

#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>

// =====================================================
// Timer
//
// Header-only utility class for measuring:
//
// 1. Wall-clock elapsed time
// 2. CPU elapsed time
//
// =====================================================

#define PROFILING

#ifdef PROFILING

#define PROFILE(context, section) \
    AccumulatedScopedTimer timer##_LINE_(context, section)

#define PROFILE_COUNTER(context, section) \
    AccumulatedScopedTimer::IncrementCounter(context, section)

#define PROFILE_COUNTER_ADD(context, section, value) \
    AccumulatedScopedTimer::IncrementCounter(context, section, value)

#define PROFILE_WAIT(context, section, t0) \
    AccumulatedScopedTimer::AccumulateWait(context, section, t0)

#define PROFILE_LOCK(lock, context, section) \
    AccumulatedScopedTimer::ProfileLockContention(lock, context, section)

#else

#define PROFILE(context, section)

#define PROFILE_COUNTER(context, section)

#define PROFILE_COUNTER_ADD(context, section, value)

#define PROFILE_WAIT(context, section, t0)

#define PROFILE_LOCK(lock, context, section) \
    lock.lock()

#endif

class Timer {
public:

    using WallClock = std::chrono::steady_clock;
    using TimePoint = WallClock::time_point;
    using CpuClock = std::clock_t;

private:

    TimePoint _wallStart;
    CpuClock  _cpuStart;

public:

    // =====================================================
    // Construction
    // =====================================================

    Timer() {
        Reset();
    }

    // =====================================================
    // Reset
    // =====================================================

    void Reset() {
        _wallStart = WallClock::now();
        _cpuStart = std::clock();
    }

    // =====================================================
    // Wall-clock elapsed time
    // =====================================================

    double ElapsedSeconds() const {
        return std::chrono::duration<double>(
            WallClock::now() - _wallStart
        ).count();
    }

    double ElapsedMilliseconds() const {
        return std::chrono::duration<double, std::milli>(
            WallClock::now() - _wallStart
        ).count();
    }

    // =====================================================
    // CPU elapsed time
    // =====================================================

    double CpuElapsedSeconds() const {
        return static_cast<double>(
            std::clock() - _cpuStart
            ) / CLOCKS_PER_SEC;
    }
    
    // =====================================================
    // Current date and time with millisecond precision
    // =====================================================
    
    static std::string CurrentDateTimeMs(bool includeDate = false)
    {
        auto now  = std::chrono::system_clock::now();
        auto ms   = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
        auto time = std::chrono::system_clock::to_time_t(now);
		const char* format = includeDate ? "%Y-%m-%d %H:%M:%S" : "%H:%M:%S";

        std::tm tm{};
        #ifdef _WIN32
        localtime_s(&tm, &time);
        #else
        localtime_r(&time, &tm);
        #endif

        std::ostringstream ss;
        ss << std::put_time(&tm, format) << '.' << std::setw(3)
           << std::setfill('0')  << ms.count();

        return ss.str();
    }

};

// =====================================================
// AccumulatedScopedTimer
// =====================================================

class AccumulatedScopedTimer {
private:

    // =====================================================
    // Profile data
    // =====================================================

    struct ProfileData {

        long long _calls = 0;

        double _totalMs = 0.0;
        double _totalCpu = 0.0;

        long long _counter = 0;
    };

    // =====================================================
    // Report line
    // =====================================================

    struct ReportLine {

        std::string _context;
        std::string _section;

        long long _calls = 0;

        double _totalMs = 0.0;
        double _avgMs = 0.0;

        double _totalCpu = 0.0;
        double _avgCpu = 0.0;

        double _percent = 0.0;

        long long _counter = 0;
    };

    // =====================================================
    // Global profiling storage
    // =====================================================

    inline static std::unordered_map<std::string, std::unordered_map<std::string, ProfileData>> _profiles;

    // =====================================================
    // Instance data
    // =====================================================

    std::string _context;
    std::string _section;

    Timer _timer;

    inline static std::mutex _profilesMutex;

public:

    // =====================================================
    // Construction
    // =====================================================

    AccumulatedScopedTimer(
        const std::string& context,
        const std::string& section
    ) :
        _context(context),
        _section(section)
    {
    }

    // =====================================================
    // Destruction
    // =====================================================

    ~AccumulatedScopedTimer() {

        double elapsedMs = _timer.ElapsedMilliseconds();
        double elapsedCpu = _timer.CpuElapsedSeconds();

        std::lock_guard<std::mutex> lock(_profilesMutex);

        auto& profile = _profiles[_context][_section];

        profile._calls++;
        profile._totalMs += elapsedMs;
        profile._totalCpu += elapsedCpu;
    }

    // =====================================================
    // Lock contention profiling
    // =====================================================

    template<class Mutex>
    static std::unique_lock<Mutex> ProfileLockContention(Mutex& mutex,
            const std::string& context,const std::string& section)
    {
    #ifdef PROFILING

        std::unique_lock<Mutex> lock(mutex, std::defer_lock);
        if (!lock.try_lock())
        {
            auto t0 = Timer::WallClock::now();
            lock.lock();
            IncrementCounter(context, section + "Contentions");
            AccumulateWait(context, section + "Contentions", t0);
        }
        return lock;

    #else

        return std::unique_lock<Mutex>(mutex);

    #endif
    }

    // =====================================================
    // Increment counter
    // =====================================================

    static void IncrementCounter(const std::string& context, const std::string& section, long long value = 1)
    {
        std::lock_guard<std::mutex> lock(_profilesMutex);
        auto& profile = _profiles[context][section];
        profile._counter += value;
    }

    // =====================================================
    // Accumulate wait time
    // =====================================================

    static void AccumulateWait(const std::string& context, const std::string& section, Timer::TimePoint start)
    {
        double elapsedMs = std::chrono::duration<double, std::milli>(Timer::WallClock::now() - start).count();
        std::lock_guard<std::mutex> lock(_profilesMutex);
        auto& profile = _profiles[context][section];
        profile._totalMs += elapsedMs;
    }

    // =====================================================
    // Reset all profiling data
    // =====================================================

    static void Reset() {
        std::lock_guard<std::mutex> lock(_profilesMutex);
        _profiles.clear();
    }

    // =====================================================
    // Reset profiling data from a specific context
    // =====================================================

    static void Reset(const std::string& context) {
        std::lock_guard<std::mutex> lock(_profilesMutex);
        _profiles.erase(context);
    }

    // =====================================================
    // Print all profiling data
    // =====================================================

    static void PrintReport() {
        PrintReport("");
    }

    // =====================================================
    // Print profiling data from a specific context
    // =====================================================

    // =====================================================
    // Profiling data as a JSON array of
    // [context, section, calls, counter, totalMs, avgMs, cpuSeconds, percent]
    // =====================================================

    static std::string ReportJson() {
        std::unordered_map<std::string, double> contextTotalsMs;
        std::vector<ReportLine> report = BuildReport("", contextTotalsMs);

        std::ostringstream out;
        out << "[";
        for (size_t i = 0; i < report.size(); i++) {
            const ReportLine& line = report[i];
            out << (i > 0 ? "," : "") << "[\"" << line._context << "\",\"" << line._section << "\"," << line._calls << ","
                << line._counter << "," << line._totalMs << "," << line._avgMs << "," << line._totalCpu << ","
                << line._percent << "]";
        }
        out << "]";
        return out.str();
    }

    // Report lines sorted by context and by total time; fills the total time of each context.
    static std::vector<ReportLine> BuildReport(const std::string& context, std::unordered_map<std::string, double>& contextTotalsMs) {

        std::lock_guard<std::mutex> lock(_profilesMutex);
        std::vector<ReportLine> report;

        // =============================================
        // Compute total time by context. Different contexts can overlap, so
        // percentages must not use one shared grand total.
        // =============================================

        for (const auto& [ctx, sections] : _profiles) {

            if (!context.empty() && ctx != context) {
                continue;
            }

            for (const auto& [section, data] : sections) {

                contextTotalsMs[ctx] += data._totalMs;
            }
        }

        // =============================================
        // Build report lines
        // =============================================

        for (const auto& [ctx, sections] : _profiles) {

            if (!context.empty() && ctx != context) {
                continue;
            }

            for (const auto& [section, data] : sections) {

                ReportLine line;

                line._context = ctx;
                line._section = section;
                line._calls = data._calls;
                line._totalMs = data._totalMs;
                line._avgMs = 0.0;
                if (data._calls > 0)
                {
                    line._avgMs = data._totalMs / static_cast<double>(data._calls);
                }
                else if (data._counter > 0)
                {
                    line._avgMs = data._totalMs / static_cast<double>(data._counter);
                }
                line._totalCpu = data._totalCpu;
                line._avgCpu = (data._calls > 0) ? data._totalCpu / static_cast<double>(data._calls) : 0.0;
                double contextTotalMs = contextTotalsMs[ctx];
                line._percent = (contextTotalMs > 0.0) ? (100.0 * data._totalMs / contextTotalMs) : 0.0;
                line._counter = data._counter;
                report.push_back(line);
            }
        }

        // =============================================
        // Sort descending by total time
        // =============================================

        std::sort(report.begin(), report.end(), 
            [](const ReportLine& a,const ReportLine& b)
                {
                    if (a._context != b._context) {
                        return a._context < b._context;
                    }
                    return a._totalMs > b._totalMs;
                }
        );
        return report;
    }

    static void PrintReport(const std::string& context) {

        std::unordered_map<std::string, double> contextTotalsMs;
        std::vector<ReportLine> report = BuildReport(context, contextTotalsMs);

        // =============================================
        // Print report
        // =============================================

        std::cout << "\n";

        std::cout
            << "==================== PROFILING ====================\n";

        if (!context.empty()) {
            std::cout
                << "Context: "
                << context
                << "\n";
        }

        std::cout << "\n";

        std::cout
            << std::left
            << std::setw(20) << "Context"
            << std::setw(30) << "Section"
            << std::setw(10) << "Calls"
            << std::setw(15) << "Counter"
            << std::setw(15) << "Total(ms)"
            << std::setw(15) << "Avg(ms)"
            << std::setw(15) << "CPU(s)"
            << std::setw(10) << "%"
            << "\n";

        std::cout
            << std::string(130, '-')
            << "\n";

        for (const auto& line : report) {

            std::cout
                << std::left
                << std::setw(20) << line._context
                << std::setw(30) << line._section
                << std::setw(10) << line._calls
                << std::setw(15) << line._counter
                << std::setw(15) << std::fixed
                << std::setprecision(3) << line._totalMs
                << std::setw(15) << line._avgMs
                << std::setw(15) << line._totalCpu
                << std::setw(10) << line._percent
                << "\n";
        }

        std::cout
            << std::string(130, '-')
            << "\n";

        if (!context.empty()) {
            std::cout
                << std::left
                << std::setw(75) << "TOTAL"
                << std::fixed
                << std::setprecision(3)
                << contextTotalsMs[context]
                << " ms\n";
        }
        else {
            std::vector<std::pair<std::string, double>> totals(
                contextTotalsMs.begin(),
                contextTotalsMs.end()
            );

            std::sort(totals.begin(), totals.end(),
                [](const auto& a, const auto& b)
                {
                    return a.first < b.first;
                }
            );

            for (const auto& [ctx, totalMs] : totals) {
                std::cout
                    << std::left
                    << std::setw(20) << ctx
                    << std::setw(55) << "TOTAL"
                    << std::fixed
                    << std::setprecision(3)
                    << totalMs
                    << " ms\n";
            }
        }

        std::cout
            << "\n===================================================\n";
    }
};

#endif
