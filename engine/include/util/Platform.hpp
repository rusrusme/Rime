//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <string>

namespace engine::platform {
    void init_build_environment();

    struct file_dialog {
        static constexpr auto AUDIO = "Audio Files (*.wav;*.mp3;*.ogg;*.flac)\0*.wav;*.mp3;*.ogg;*.flac\0All Files (*.*)\0*.*\0";
        static constexpr auto IMAGE = "Image Files (*.png;*.jpg;*.jpeg;*.tga;*.bmp;*.dds;*.hdr)\0*.png;*.jpg;*.jpeg;*.tga;*.bmp;*.dds;*.hdr\0All Files (*.*)\0*.*\0";
        static constexpr auto SCENE = "Scene Files (*.scene)\0*.scene\0All Files (*.*)\0*.*\0";
        static constexpr auto ALL   = "All Files (*.*)\0*.*\0";
    };

    class file {
    public:
        static std::string open_file(const char* filter = file_dialog::ALL);
        static std::string save_file(const char* filter = file_dialog::ALL, const char* extension = nullptr);
    };

    class shell {
    public:
        static void open_url(const std::string& url);
    };
}