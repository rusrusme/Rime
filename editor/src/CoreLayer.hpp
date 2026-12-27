//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <memory>

#include "core/Layer.hpp"
#include "render/Framebuffer.hpp"
#include "scene/ViewportGrid.hpp"

namespace editor {
    using namespace engine;

    class CoreLayer : public Layer {
    public:
        void on_attach(SystemContext& context) override;
        void on_detach(SystemContext& context) override;

        void on_update(SystemContext& context, float dt) override;
        void on_render(SystemContext& context, float dt) override;
        void on_event(SystemContext& context, Event& event) override;

    private:
        bool controlling_cam_ = false;

        std::unique_ptr<Framebuffer> msaa_fb_{nullptr};
        std::unique_ptr<Framebuffer> resolve_fb_{nullptr};

        ViewportGrid grid_;
    };
}
