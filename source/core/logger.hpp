/**
 * @file logger.hpp
 * @brief Util to handle error logging
 * @author Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once
#include <cstdio>
#if defined(__NDS__)
#include <nds.h>
#endif
#include <source_location>
#include <string_view>
#include <utility>

enum class LogSeverity
{
    DEBUG,
    WARNING,
    ERROR,
    FATAL,
};

/**
 * @brief Logs a diagnostic message and halts only for fatal messages
 *
 * @warning Fatal severity will freeze the program when called
 *
 * @param severity the log severity level
 * @param message the message to print
 * @param location the calling code's location, captured automatically; don't pass it
 */
void logMessage(LogSeverity severity,
                std::string_view message,
                std::source_location location = std::source_location::current());

/**
 * @brief Logs a fatal diagnostic message and terminates execution.
 *
 * @warning Freezes on Nintendo DS hardware and aborts in host builds.
 *
 * @param message Fatal diagnostic message to record.
 * @param location Calling code location captured automatically.
 */
[[noreturn]] inline void logFatal(std::string_view message,
                                  std::source_location location = std::source_location::current())
{
    logMessage(LogSeverity::FATAL, message, location);
    std::unreachable();
}

/**
 * @brief Verifies a runtime or `constexpr` precondition, terminating via @ref logFatal on failure.
 *
 * @param condition Precondition expression expected to hold.
 * @param message Fatal diagnostic message logged when @p condition is `false`.
 * @param location Calling code location captured automatically.
 */
constexpr void checkPrecondition(bool condition,
                                 std::string_view message,
                                 std::source_location location = std::source_location::current())
{
    if (!condition) [[unlikely]]
    {
        logFatal(message, location);
    }
}

/**
 * @brief Clears the log file for a fresh game session
 */
void clearLog();
