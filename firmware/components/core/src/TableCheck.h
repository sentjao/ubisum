#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

// Compile-time completeness of the machine's tables (table document, draft 3,
// section 5). A table is written as rows in any order; build() places them by
// key and reports the FIRST problem it finds instead of failing on its own: a
// static_assert needs a constant condition, so the check is made on the
// returned value. A table is used like this:
//
//     constexpr auto kBuilt = table::build<Key, Col, Cell, kRows, kCols>(kRowsInSource);
//     static_assert(table::isValid<kBuilt.error.problem, kBuilt.error.row, kBuilt.error.column>);
//
// RequireValid takes three enum values, not one struct: every compiler then
// names the problem, the row and the column in the diagnostic, e.g.
// RequireValid<Problem::EmptyCell, EventKey::TimerHeartbeat, Column::TripStopped>
// (clang prints a struct argument as bare numbers).
//
// A cell left out of a row is reported (EmptyCell). Nothing is filled with a
// default cell: that would hide the mistake.

namespace ubisum::table {

enum class Problem : uint8_t {
    None,
    BadKey,        // A row key outside the table.
    MissingRow,    // A key without a row.
    DuplicateRow,  // A key with two rows.
    EmptyCell,     // A row with a null cell.
};

template <typename Key, typename Col>
struct Error {
    Problem problem;
    Key     row;
    Col     column;
};

// One cell as written in a row. A cell left out of a row stays "not given" and
// is reported as EmptyCell. Why not a null pointer: GCC 13 with
// -fsanitize=null refuses to compare a function pointer with nullptr in a
// constant expression, so the check could not run in the sanitizer build.
// An explicit nullptr does not compile at all: a cell is a function.
template <typename Cell>
struct Slot {
    Cell cell{};
    bool given = false;

    constexpr Slot() = default;
    // Implicit on purpose: a row lists its cells as plain function names.
    constexpr Slot(Cell c) : cell(c), given(true) {}
    Slot(std::nullptr_t) = delete;
};

template <typename Key, typename Cell, std::size_t kCols>
struct Row {
    Key                              key;
    std::array<Slot<Cell>, kCols>    cells;
};

template <typename Key, typename Col, typename Cell, std::size_t kRows, std::size_t kCols>
struct Built {
    std::array<std::array<Cell, kCols>, kRows> cells{};
    // On success the error names no row and no column: one past the last.
    Error<Key, Col> error{Problem::None, static_cast<Key>(kRows), static_cast<Col>(kCols)};
};

template <typename Key, typename Col, typename Cell, std::size_t kRows, std::size_t kCols>
consteval Built<Key, Col, Cell, kRows, kCols> build(std::span<const Row<Key, Cell, kCols>> rows)
{
    using Result = Built<Key, Col, Cell, kRows, kCols>;
    Result result;
    std::array<bool, kRows> seen{};
    const Col noColumn = static_cast<Col>(kCols);

    for (const Row<Key, Cell, kCols>& row : rows)
    {
        const std::size_t r = static_cast<std::size_t>(row.key);
        if (r >= kRows)
            return Result{result.cells, {Problem::BadKey, row.key, noColumn}};
        if (seen[r])
            return Result{result.cells, {Problem::DuplicateRow, row.key, noColumn}};
        seen[r] = true;
        for (std::size_t c = 0; c < kCols; ++c)
        {
            if (!row.cells[c].given)
                return Result{result.cells, {Problem::EmptyCell, row.key, static_cast<Col>(c)}};
            result.cells[r][c] = row.cells[c].cell;
        }
    }
    for (std::size_t r = 0; r < kRows; ++r)
    {
        if (!seen[r])
            return Result{result.cells, {Problem::MissingRow, static_cast<Key>(r), noColumn}};
    }
    return result;
}

template <Problem P, auto R, auto C>
struct RequireValid {
    static_assert(P == Problem::None,
                  "Invalid machine table: see the problem, row and column in RequireValid<...>");
    static constexpr bool value = true;
};

template <Problem P, auto R, auto C>
inline constexpr bool isValid = RequireValid<P, R, C>::value;

} // namespace ubisum::table
