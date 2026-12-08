#include <source_location>
#include <spdlog/spdlog.h>

extern "C" __declspec(dllexport) const char* cno_privacy_probe()
{
    spdlog::info("Compass build qualification");
    return std::source_location::current().file_name();
}
