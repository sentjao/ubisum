// Build-time checks of TableCheck.h (table document, draft 3, section 5).
//
// Built only by the TableCheck.* tests, once per mistake: each -D below breaks
// a small table the way a real edit could, and the test expects the build to
// fail with the problem named in the diagnostic, e.g.
// RequireValid<Problem::EmptyCell, Key::Heartbeat, Col::Trip>. Without any -D
// the table is valid and must build: that proves the harness itself works.

#include "TableCheck.h"
#include <cstddef>
#include <cstdint>

namespace {

enum class Key : uint8_t { MotionStarted, MotionStopped, Heartbeat, Count };
enum class Col : uint8_t { Setup, Guard, Trip, Count };

using Cell = void (*)(int&);

void ignore(int&) {}
void startCheck(int& x) { x = 1; }
void sendHeartbeat(int& x) { x = 2; }

constexpr std::size_t kRows = static_cast<std::size_t>(Key::Count);
constexpr std::size_t kCols = static_cast<std::size_t>(Col::Count);

using Row = ubisum::table::Row<Key, Cell, kCols>;

constexpr Row kTable[] = {
    //                    Setup   Guard          Trip
    {Key::MotionStarted, {ignore, startCheck,    ignore}},
#ifndef BAD_MISSING
    {Key::MotionStopped, {ignore, ignore,        ignore}},
#endif
#ifdef BAD_DUPLICATE
    {Key::MotionStarted, {ignore, startCheck,    ignore}},
#endif
#ifdef BAD_EMPTY
    {Key::Heartbeat,     {ignore, sendHeartbeat}},  // The Trip cell is forgotten.
#else
    {Key::Heartbeat,     {ignore, sendHeartbeat, ignore}},
#endif
#ifdef BAD_KEY
    {Key::Count,         {ignore, ignore,        ignore}},
#endif
};

constexpr auto kBuilt = ubisum::table::build<Key, Col, Cell, kRows, kCols>(kTable);
static_assert(ubisum::table::isValid<kBuilt.error.problem, kBuilt.error.row, kBuilt.error.column>);

} // namespace

int main() {
    int x = 0;
    kBuilt.cells[static_cast<std::size_t>(Key::Heartbeat)][static_cast<std::size_t>(Col::Guard)](x);
    return x == 2 ? 0 : 1;
}
