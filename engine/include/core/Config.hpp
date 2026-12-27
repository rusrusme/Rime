//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <fstream>
#include <sstream>

#include "Log.hpp"

namespace engine::config {
    constexpr auto ENGINE_TITLE = "Rime";

    // Window
    inline int WINDOW_WIDTH  = 1600;
    inline int WINDOW_HEIGHT = 900;
    inline int WINDOW_X      = -1; // -1 indicates default OS centered placement
    inline int WINDOW_Y      = -1;
    inline bool IS_MAXIMIZED = false;
    inline bool IS_VSYNC     = false;

    // Frames
    inline int target_fps_index = 0;
    const int fps_presets[]     = {60, 120, INT32_MAX};
    constexpr int num_presets   = std::size(fps_presets);

    inline int target_fps() {
        return fps_presets[target_fps_index];
    }

    // Config
    constexpr auto CONFIG_FILE_PATH = "rime.config";

    inline void load() {
        std::ifstream file(CONFIG_FILE_PATH);
        if (!file.is_open()) return;

        std::string line;
        while (std::getline(file, line)) {
            if (line.empty() || line[0] == '#' || line[0] == ';') continue;

            std::istringstream iss(line);
            std::string key;
            if (!(iss >> key)) continue;

            if (key == "is_vsync") {
                int int_val;
                if (iss >> int_val) {
                    IS_VSYNC = int_val != 0;
                }
                else {
                    iss.clear();
                    std::string str_val;
                    if (iss >> str_val) {
                        IS_VSYNC = str_val == "true" || str_val == "1";
                    }
                }
            }
            else if (key == "window_width") {
                iss >> WINDOW_WIDTH;
            }
            else if (key == "window_height") {
                iss >> WINDOW_HEIGHT;
            }
            else if (key == "window_x") {
                iss >> WINDOW_X;
            }
            else if (key == "window_y") {
                iss >> WINDOW_Y;
            }
            else if (key == "is_maximized") {
                int val;
                if (iss >> val) IS_MAXIMIZED = (val != 0);
            }
        }
        CORE_TRACE("Configuration settings loaded");
    }

    inline void save() {
        std::ofstream file(CONFIG_FILE_PATH);
        if (!file.is_open()) {
            CORE_ERROR("Failed to open '{0}' for writing config", CONFIG_FILE_PATH);
            return;
        }
        file << "is_vsync " << (IS_VSYNC ? 1 : 0) << "\n";
        file << "window_width " << WINDOW_WIDTH << "\n";
        file << "window_height " << WINDOW_HEIGHT << "\n";
        file << "window_x " << WINDOW_X << "\n";
        file << "window_y " << WINDOW_Y << "\n";
        file << "is_maximized " << (IS_MAXIMIZED ? 1 : 0) << "\n";

        CORE_TRACE("Configuration saved");
    }
}