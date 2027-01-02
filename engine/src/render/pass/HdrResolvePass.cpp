//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/pass/HdrResolvePass.hpp"

#include "render/Framebuffer.hpp"
#include "render/RenderContext.hpp"
#include "render/SceneRenderer.hpp"

namespace engine {
    void HdrResolvePass::execute(RenderFrameContext& frame) {
        frame.rc.set_depth_write(true);
        if (frame.settings.wireframe) {
            frame.rc.set_wireframe(false);
        }

        if (frame.hdr_samples > 1 && frame.hdr_msaa_fbo && frame.hdr_fbo) {
            ScopedDebugGroup dbg(frame.rc, "HDR MSAA Resolve");
            frame.hdr_msaa_fbo->blit_to(*frame.hdr_fbo, ClearFlags::Color);
        }
    }
}