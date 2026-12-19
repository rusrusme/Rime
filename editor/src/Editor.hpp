//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include "core/RimeApplication.hpp"

namespace editor {
    using namespace engine;

    class Editor : public RimeApplication {
    public:
        Editor() : RimeApplication(config::ENGINE_TITLE) {

        }
        ~Editor() override = default;

    protected:
        void init(SystemContext& context) override {

        }
    };
}
