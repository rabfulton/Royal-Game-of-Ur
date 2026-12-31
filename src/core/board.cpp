#include "board.h"

namespace ur {
Route route(Side side)
{
    const int home = side == Side::upper ? 0 : 2;
    return {{
        {3, home, false}, {2, home, false}, {1, home, false}, {0, home, true},
        {0, 1, false}, {1, 1, false}, {2, 1, false}, {3, 1, true},
        {4, 1, false}, {5, 1, false}, {6, 1, false}, {7, 1, false},
        {7, home, false}, {6, home, true}
    }};
}
} // namespace ur
