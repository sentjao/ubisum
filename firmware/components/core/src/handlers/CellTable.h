#pragma once
#include "../Column.h"
#include "../EventKey.h"
#include "Cells.h"

namespace ubisum::handlers {

// The cell for a position and an event (table document, draft 3, section 3).
// Never null: the table is checked at build time.
Cell cellFor(Column column, EventKey key);

} // namespace ubisum::handlers
