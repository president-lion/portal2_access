#pragma once
#include <string>

namespace p2a {

// Folder the plugin DLL lives in, with a trailing backslash.
const std::string &ModDir();
void LogInit();
void LogShutdown();
// Debug log (p2a.log). printf-style, one line per call.
void Log(const char *fmt, ...);
// A tagged line in a named log (speech.log, menu.log ...), timestamped.
void LogTo(const char *file, const char *line);
double Now();
bool HasLaunchFlag(const char *flag);

std::string WideToUtf8(const wchar_t *w);

} // namespace p2a
