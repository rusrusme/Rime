//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

namespace engine {
    using MouseCode = int;

    namespace Mouse {
        constexpr MouseCode MOUSE_BUTTON_1      = 0;
        constexpr MouseCode MOUSE_BUTTON_2      = 1;
        constexpr MouseCode MOUSE_BUTTON_3      = 2;
        constexpr MouseCode MOUSE_BUTTON_4      = 3;
        constexpr MouseCode MOUSE_BUTTON_5      = 4;
        constexpr MouseCode MOUSE_BUTTON_6      = 5;
        constexpr MouseCode MOUSE_BUTTON_7      = 6;
        constexpr MouseCode MOUSE_BUTTON_8      = 7;
        constexpr MouseCode MOUSE_BUTTON_LAST   = MOUSE_BUTTON_8;
        constexpr MouseCode MOUSE_BUTTON_LEFT   = MOUSE_BUTTON_1;
        constexpr MouseCode MOUSE_BUTTON_RIGHT  = MOUSE_BUTTON_2;
        constexpr MouseCode MOUSE_BUTTON_MIDDLE = MOUSE_BUTTON_3;
    }
}