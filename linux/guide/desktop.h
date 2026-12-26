#pragma once
#include "guide/files.h"
#include "xbe_hd_ui_restored.h"
#include <SDL3/SDL.h>
#include <memory>
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_MAX_DIMENSIONS 4096
#include <stb_image.h>

namespace trial_online {
inline void OpenBrowser(const std::string& url) {
    if (!url.starts_with("https://xb.live/")) return;
    auto data = std::make_unique<std::string>(url);
    if (SDL_RunOnMainThread([](void* value){
        std::unique_ptr<std::string> text(static_cast<std::string*>(value));
        SDL_OpenURL(text->c_str());
    },data.get(),false)) data.release();
}

// Import the selected picture only. Store no path or source metadata.
inline bool LoadGamerpicImage(const char* path, std::vector<uint8_t>& pixels) {
    std::vector<uint8_t> bytes;
    if (!ReadFile(path,16u*1024*1024,bytes,false)) return false;
    int width=0, height=0;
    std::unique_ptr<stbi_uc,decltype(&stbi_image_free)> rgba(
        stbi_load_from_memory(bytes.data(),int(bytes.size()),&width,&height,nullptr,STBI_rgb_alpha),stbi_image_free);
    if (!rgba || width<=0 || height<=0 || width>4096 || height>4096) return false;
    auto w=uint32_t(width), h=uint32_t(height), side=std::min(w,h);
    // Fit uses alpha-weighted coverage and preserves channel order.
    uc_hd_ui::Image source{w,h,std::vector<uint8_t>(rgba.get(),rgba.get()+w*h*4)};
    uc_hd_ui::Image result{64,64,std::vector<uint8_t>(64*64*4)};
    uc_hd_ui::restored::Fit(source,{(w-side)/2,(h-side)/2,side,side},result,{0,0,64,64});
    pixels=std::move(result.bgra);
    return true;
}

template<class Import>
inline bool ChooseGamerpic(const std::shared_ptr<Import>& request, SDL_Window* owner) {
    struct Pending {std::shared_ptr<Import> request; SDL_Window* owner;};
    auto* pending = new(std::nothrow) Pending{request,owner};
    if (!pending) return false;
    if (SDL_RunOnMainThread([](void* context){
        static constexpr SDL_DialogFileFilter filters[]={{"Pictures","png;jpg;jpeg;bmp"}};
        SDL_ShowOpenFileDialog([](void* context,const char* const* files,int){
            std::unique_ptr<Pending> job(static_cast<Pending*>(context));
            auto& result=*job->request;
            result.cancelled=files&&!files[0];
            try { if (files&&files[0]) result.loaded=LoadGamerpicImage(files[0],result.pixels); }
            catch (...) {}
            result.done.store(true,std::memory_order_release);
        },context,static_cast<Pending*>(context)->owner,filters,1,nullptr,false);
    },pending,false)) return true;
    delete pending;
    return false;
}
}
