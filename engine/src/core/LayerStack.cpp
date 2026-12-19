//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "LayerStack.hpp"

namespace engine {
    LayerStack::~LayerStack() = default;

    void LayerStack::push_layer(std::unique_ptr<Layer> layer) {
        layers_.emplace(layers_.begin() + insert_index_, std::move(layer));
        insert_index_++;
    }

    void LayerStack::push_overlay(std::unique_ptr<Layer> overlay) {
        layers_.emplace_back(std::move(overlay));
    }

    std::unique_ptr<Layer> LayerStack::pop_layer(Layer* layer, SystemContext& context) {
        const auto it = std::find_if(layers_.begin(), layers_.begin() + insert_index_, [layer](const std::unique_ptr<Layer>& ptr) { return ptr.get() == layer; });

        if (it != layers_.begin() + insert_index_) {
            (*it)->on_detach(context);
            std::unique_ptr<Layer> removed = std::move(*it);
            layers_.erase(it);
            insert_index_--;
            return removed;
        }
        return nullptr;
    }

    std::unique_ptr<Layer> LayerStack::pop_overlay(Layer* overlay, SystemContext& context) {
        const auto it = std::find_if(layers_.begin() + insert_index_, layers_.end(), [overlay](const std::unique_ptr<Layer>& ptr) { return ptr.get() == overlay; });

        if (it != layers_.end()) {
            (*it)->on_detach(context);
            std::unique_ptr<Layer> removed = std::move(*it);
            layers_.erase(it);
            return removed;
        }
        return nullptr;
    }
}
