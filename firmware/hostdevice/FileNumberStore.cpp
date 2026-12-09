#include "FileNumberStore.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>

namespace ubisum::hostdevice {

namespace {

// The file as read: kind -> value; false when a line does not parse.
bool readAll(const std::string& path, std::map<unsigned, uint32_t>& values)
{
    std::ifstream in(path);
    if (!in)
        return true;   // No file yet: a clean chip.
    unsigned      kind = 0;
    unsigned long value = 0;
    while (in >> kind >> value)
    {
        values[kind] = static_cast<uint32_t>(value);
    }
    return in.eof();
}

} // namespace

LoadOutcome FileNumberStore::load(NumberKind kind, uint32_t& value)
{
    std::map<unsigned, uint32_t> values;
    if (!readAll(path_, values))
        return LoadOutcome::Failed;
    const auto it = values.find(static_cast<unsigned>(kind));
    if (it == values.end())
        return LoadOutcome::Absent;
    value = it->second;
    return LoadOutcome::Found;
}

bool FileNumberStore::save(NumberKind kind, uint32_t value)
{
    std::map<unsigned, uint32_t> values;
    readAll(path_, values);
    values[static_cast<unsigned>(kind)] = value;
    const std::string temp = path_ + ".new";
    {
        std::ofstream out(temp, std::ios::trunc);
        for (const auto& [k, v] : values)
        {
            out << k << ' ' << v << '\n';
        }
        if (!out.flush())
            return false;
    }
    std::error_code error;
    std::filesystem::rename(temp, path_, error);
    return !error;
}

} // namespace ubisum::hostdevice
