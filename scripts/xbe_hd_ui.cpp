#include "xbe_hd_ui.h"
#include "xbe_hd_ui_filter.h"
#include "xbe_hd_ui_artwork.h"
#include "xbe_hd_ui_reconstruct.h"
#include "kernel/disc.h"
extern "C" {
#include "native/font.h"
#include "native/texture_asset/texture_asset.h"
}
#include <atomic>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

namespace uc_hd_ui {
namespace {
constexpr size_t kArchiveLimit=16*1024*1024, kEntryLimit=2*1024*1024;
// Bounded startup storage for the complete UI inventory with restored 4x art.
constexpr size_t kSourceLimit=16*1024*1024, kMemoryLimit=512*1024*1024;
constexpr size_t kMissing=size_t(-1);
constexpr const char* kFonts[]={"small","medium","large","credits","time","debug"};
using Archive=std::unique_ptr<UCArchive,decltype(&uc_archive_close)>;
struct Bytes { UCArchiveBytes value{}; ~Bytes(){uc_archive_bytes_free(&value);} };
struct Texture { UCTextureAsset value{}; ~Texture(){uc_texture_free(&value);} };
struct Asset {
    uint32_t width=0,height=0,format=0;
    uint64_t hash=0;
    std::vector<uint8_t> source;
    Image image;
    bool restored=false;
    Image original_weapon{};
    bool hud=false;
};
struct Store {
    std::vector<Asset> assets;
    std::array<size_t,6> fonts{kMissing,kMissing,kMissing,kMissing,kMissing,kMissing};
    size_t buttons=kMissing;
    std::array<size_t,std::size(kWeaponNames)> weapons=[] {
        std::array<size_t,std::size(kWeaponNames)> indices{};indices.fill(kMissing);return indices;
    }();
    Statistics stats;
};
Store store;
std::once_flag initialized;

uint64_t Hash(const uint8_t* bytes,size_t size) {
    uint64_t hash=1469598103934665603ull;
    for(size_t i=0;i<size;++i){hash^=bytes[i];hash*=1099511628211ull;}
    return hash;
}
float F32(const uint8_t* bytes) {float value;std::memcpy(&value,bytes,4);return value;}
std::string Name(const UCArchiveEntry& entry) {
    std::string name(reinterpret_cast<const char*>(entry.name),entry.name_bytes-1);
    for(char& c:name){if(c>='A'&&c<='Z')c+=char('a'-'A');if(c=='/')c='\\';}
    return name;
}
Archive Open(const std::filesystem::path& game,const char* name) {
    std::vector<uint8_t> bytes;
    if(const auto* disc=kernel::MountedDisc()) {
        const auto* entry=disc->Find(name);
        if(!entry||entry->dir||entry->size<200||entry->size>kArchiveLimit||!disc->Load(name,bytes))return {nullptr,uc_archive_close};
    } else {
        std::ifstream file(game/name,std::ios::binary|std::ios::ate);
        if(!file)return {nullptr,uc_archive_close};
        auto size=file.tellg();if(size<200||size>std::streamoff(kArchiveLimit))return {nullptr,uc_archive_close};
        bytes.resize(size_t(size));file.seekg(0);
        if(!file.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(bytes.size())))return {nullptr,uc_archive_close};
    }
    UCArchive* result=nullptr;
    if(bytes.size()>kArchiveLimit||uc_archive_copy(bytes.data(),bytes.size(),&result)!=UC_AR_OK)return {nullptr,uc_archive_close};
    return {result,uc_archive_close};
}
bool Read(const UCArchive* archive,const std::string& name,Bytes& bytes) {
    for(size_t i=0;i<uc_archive_count(archive);++i) {
        const auto* entry=uc_archive_entry(archive,i);
        if(Name(*entry)==name)return entry->unpacked_bytes<=kEntryLimit&&
            uc_archive_read(archive,i,UC_AR_LOCAL_PAYLOAD,&bytes.value)==UC_AR_OK;
    }
    return false;
}

// Validate every cell before modifying any alpha; malformed/overlapping atlases
// keep the filtered original instead of guessing glyph boundaries.
bool FontContours(const UCArchive* metrics,const char* name,uint32_t width,uint32_t height,
                  const std::vector<uint8_t>& source,std::vector<uint8_t>& output) {
    Bytes bytes;UCFont font{};
    if(!metrics||!Read(metrics,std::string("fonts\\")+name+".abc",bytes)||
       uc_font_read(bytes.value.data,bytes.value.size,&font)||font.height<=0||font.height>128||
       std::floor(font.height)!=font.height)return false;
    using Cell=filter::font_detail::Cell;
    std::vector<Cell> cells;
    std::vector<uint8_t> occupied(size_t(width)*height,0);
    for(uint32_t i=0;i<font.count;++i) {
        const uint8_t* g=font.glyphs+i*24;
        Cell c{F32(g)*width,F32(g+4)*height,F32(g+8)*width,F32(g+12)*height};
        const int glyph_width=int16_t(filter::detail::U16(g+18));
        if(std::abs(c.x1-c.x0-glyph_width)>.01f||std::abs(c.y1-c.y0-font.height)>.01f)return false;
        for(float value:{c.x0,c.y0,c.x1,c.y1})if(std::abs(value-std::round(value))>.001f)return false;
        c={std::round(c.x0),std::round(c.y0),std::round(c.x1),std::round(c.y1)};
        if(c.x0<0||c.y0<0||c.x1>width||c.y1>height||c.x1<c.x0||c.y1<=c.y0)return false;
        if(c.x1==c.x0)continue;
        if(std::any_of(cells.begin(),cells.end(),[&](Cell old){return c.x0==old.x0&&c.y0==old.y0&&c.x1==old.x1&&c.y1==old.y1;}))continue;
        for(unsigned y=unsigned(c.y0);y<unsigned(c.y1);++y)for(unsigned x=unsigned(c.x0);x<unsigned(c.x1);++x)
            if(occupied[size_t(y)*width+x]++)return false;
        cells.push_back(c);
    }
    for(const auto& cell:cells)filter::font_detail::RestoreCell(width,source,cell,output);
    for(size_t i=0;i<output.size();i+=4)if(!output[i+3])output[i]=output[i+1]=output[i+2]=0;
    reconstruct::FontFace(name,width,height,source,cells,output);
    return true;
}
int FontIndex(const std::string& name) {
    for(unsigned i=0;i<std::size(kFonts);++i)
        if(name==std::string("fonts\\")+kFonts[i]+"%4b%.tga")return int(i);
    return -1;
}
bool UiName(const std::string& name,bool hud_only) {
    // Shared with world materials: a font-folder alias is not UI-only artwork.
    if(name=="font\\font_untextured.tga")return false;
    if(!(name.ends_with(".tga")||name.ends_with(".tga=nomipmap")))return false;
    if(hud_only)return name.starts_with("hud\\");
    return name.starts_with("frontend\\")||name.starts_with("font\\")||name.starts_with("fonts\\");
}
struct Job {
    std::string name;
    Texture texture;
    uint32_t format=0;
    uint64_t hash=0;
    size_t found=kMissing;
    Image image;
    bool applied=false,contoured=false,ok=false;
};
// Workers read the last published inventory and own their decoded pixels.
bool Convert(Job& job,const Store& out,const UCArchive* metrics,const std::filesystem::path& artwork_directory) {
    const auto& t=job.texture.value;
    const auto& name=job.name;
    const auto format=job.format;
    const int font=FontIndex(name);
    const bool buttons=name=="font\\font_buttons.tga";
    constexpr std::string_view multiplayer_prefix="frontend\\frt_content\\level_image_mp0";
    const bool multiplayer_preview=t.width==256&&t.height==256&&
        name.size()==multiplayer_prefix.size()+1+sizeof("%24b%.tga")-1&&name.starts_with(multiplayer_prefix)&&
        name[multiplayer_prefix.size()]>='1'&&name[multiplayer_prefix.size()]<='9'&&name.ends_with("%24b%.tga");
    const bool hud=name.starts_with("hud\\");
    const unsigned scale=(font>=0||buttons||hud||std::max(t.width,t.height)<256||
        multiplayer_preview||reconstruct::LetteringScale4(name.c_str(),t.width,t.height))?4:2;
    const auto* artwork=restored::Find(restored::kArtwork,name,t.width,t.height,format,{t.storage,t.storage_bytes});
    auto& found=job.found;
    for(size_t i=0;i<out.assets.size();++i) {
        const auto& a=out.assets[i];
        if(a.width==t.width&&a.height==t.height&&a.format==format&&a.hash==job.hash&&
           a.source.size()==t.storage_bytes&&!std::memcmp(a.source.data(),t.storage,t.storage_bytes)){found=i;break;}
    }
    const bool try_restored=artwork&&(found==kMissing||!out.assets[found].restored);
    if(found==kMissing||out.assets[found].image.width<t.width*scale||try_restored) {
        const size_t pixels=size_t(t.width)*t.height*4*scale*scale;
        const size_t previous=found==kMissing?0:out.assets[found].image.bgra.size();
        const size_t extra_source=found==kMissing?t.storage_bytes:0;
        if(out.stats.source_bytes+extra_source>kSourceLimit||
           out.stats.source_bytes+extra_source+out.stats.pixel_bytes-previous+pixels>kMemoryLimit)return false;
        std::vector<uint8_t> decoded;
        if(!filter::DecodeNative(t.width,t.height,format,{t.mips[0].data,t.mips[0].slice_pitch},decoded))return false;
        const size_t restored_pixels=size_t(t.width)*t.height*4*16;
        if(try_restored&&out.stats.source_bytes+extra_source+out.stats.pixel_bytes-previous+restored_pixels<=kMemoryLimit) {
            const auto alpha=artwork->alpha==restored::AlphaPolicy::Source?
                filter::Upscale(t.width,t.height,decoded,4):std::vector<uint8_t>{};
            job.applied=restored::Load(*artwork,artwork_directory,alpha,job.image,decoded);
        }
        // A failed optional replacement cannot downgrade an existing alias.
        if(!job.applied&&(found==kMissing||out.assets[found].image.width<t.width*scale)) {
            job.image={t.width*scale,t.height*scale,filter::Upscale(t.width,t.height,decoded,scale)};
            if(job.image.bgra.size()!=pixels)return false;
            reconstruct::Hud(name.c_str(),t.width,t.height,decoded,scale,job.image.bgra);
            job.contoured=font>=0&&FontContours(metrics,kFonts[font],t.width,t.height,decoded,job.image.bgra);
        }
    }
    return true;
}
void Publish(Store& out,Job& job) {
    if(!job.ok){++out.stats.rejected;return;}
    const auto& t=job.texture.value;
    const auto& name=job.name;
    const auto format=job.format;
    auto found=job.found;
    if(!job.image.bgra.empty()) {
        const bool panel_2x=job.image.width==t.width*2;
        const size_t pixels=job.image.bgra.size();
        if(found==kMissing) {
            Asset a{t.width,t.height,format,job.hash,{t.storage,t.storage+t.storage_bytes},std::move(job.image),job.applied};
            out.assets.push_back(std::move(a));found=out.assets.size()-1;
            ++out.stats.images;out.stats.source_bytes+=t.storage_bytes;
            if(panel_2x)++out.stats.panels_2x;
        } else {
            auto& previous=out.assets[found];
            if(previous.image.width==t.width*2&&!panel_2x)--out.stats.panels_2x;
            out.stats.pixel_bytes-=previous.image.bgra.size();
            previous.image=std::move(job.image);previous.restored=job.applied;
        }
        out.stats.pixel_bytes+=pixels;
        if(job.applied)++out.stats.restored_images;
        if(job.contoured)++out.stats.contoured_fonts;
    }
    const int font=FontIndex(name);
    if(font>=0&&out.fonts[font]==kMissing){out.fonts[font]=found;++out.stats.fonts;}
    if(name=="font\\font_buttons.tga")out.buttons=found;
    if(name.starts_with("hud\\"))out.assets[found].hud=true;
    for(unsigned i=0;i<std::size(kWeaponNames);++i) {
        if(name!=std::string("hud\\hud_weapons_o_")+kWeaponNames[i]+".tga=nomipmap")continue;
        if(found==kMissing||t.width!=64||t.height!=32||format!=15)break;
        auto& original=out.assets[found].original_weapon;
        if(original.bgra.empty()) {
            std::vector<uint8_t> decoded;
            if(!filter::DecodeNative(t.width,t.height,format,{t.mips[0].data,t.mips[0].slice_pitch},decoded))break;
            if(out.stats.source_bytes+out.stats.pixel_bytes+decoded.size()>kMemoryLimit)break;
            out.stats.pixel_bytes+=decoded.size();original={t.width,t.height,std::move(decoded)};
        }
        out.weapons[i]=found;break;
    }
}
void Prepare(Store& out,const std::filesystem::path& game) {
    auto metrics=Open(game,"dialoguefonts.lst");
    const auto artwork_directory=restored::Directory();
    std::vector<std::unique_ptr<Job>> jobs;
    size_t sources=0,pixels=0;
    const unsigned lanes=std::clamp(std::thread::hardware_concurrency(),1u,4u);
    auto finish=[&] {
        if(jobs.empty())return;
        std::atomic_size_t next{0};
        auto convert=[&] {
            for(;;) {
                const auto i=next.fetch_add(1,std::memory_order_relaxed);
                if(i>=jobs.size())return;
                try {jobs[i]->ok=Convert(*jobs[i],out,metrics.get(),artwork_directory);}
                catch(const std::exception&){} // Keep original artwork for this entry.
            }
        };
        {
            std::array<std::jthread,3> workers;
            for(size_t i=1;i<lanes&&i<jobs.size();++i) {
                try {workers[i-1]=std::jthread(convert);}
                catch(const std::exception&){break;} // Caller drains the same queue.
            }
            convert();
        }
        for(auto& job:jobs)Publish(out,*job);
        jobs.clear();sources=pixels=0;
    };
    // Fixed known frontend, mission and equipment sources; only named UI is
    // decoded. New equipment archives must be audited before joining this list.
    for(const auto& source:detail::kSources) {
        auto archive=Open(game,source.file);if(!archive)continue;
        for(size_t i=0;i<uc_archive_count(archive.get());++i) {
            const auto* entry=uc_archive_entry(archive.get(),i);
            auto name=Name(*entry);
            if(!UiName(name,source.hud_only))continue;
            auto job=std::make_unique<Job>();
            auto& t=job->texture.value;
            if(entry->unpacked_bytes>kEntryLimit||uc_texture_load(archive.get(),i,UC_AR_LOCAL_PAYLOAD,&t)!=UC_TEXTURE_OK) {
                ++out.stats.rejected;continue;
            }
            job->format=t.format==UC_TEXTURE_BC1_UNORM?12:t.format==UC_TEXTURE_BC3_UNORM?15:0;
            if(!job->format||t.width>1024||t.height>1024||t.storage_bytes>kEntryLimit){++out.stats.rejected;continue;}
            job->name=std::move(name);
            job->hash=Hash(t.storage,t.storage_bytes);
            // Keep aliases in archive order. Reserve the largest possible 4x
            // replacement plus its original weapon icon before running a batch.
            const size_t budget=size_t(t.width)*t.height*4*16+(t.width==64&&t.height==32?64*32*4:0);
            if(jobs.size()>=32||pixels+budget>64*1024*1024||
               out.stats.source_bytes+sources+t.storage_bytes>kSourceLimit||
               out.stats.source_bytes+sources+t.storage_bytes+out.stats.pixel_bytes+pixels+budget>kMemoryLimit||
               std::any_of(jobs.begin(),jobs.end(),[&](const auto& queued){return queued->hash==job->hash;}))finish();
            sources+=t.storage_bytes;pixels+=budget;
            jobs.push_back(std::move(job));
        }
    }
    finish();
}
}

void Initialize(const std::filesystem::path& game) {
    std::call_once(initialized,[&]{
        // Failure leaves the original art available; nothing is written to disc.
        try {Prepare(store,game);} catch(const std::exception&){++store.stats.rejected;}
    });
}
const Image* Match(uint32_t width,uint32_t height,uint32_t format,const uint8_t* payload,size_t bytes) {
    if(!payload||!bytes||bytes>kEntryLimit||!width||!height||(format!=12&&format!=15))return nullptr;
    for(const auto& a:store.assets)
        if(a.width==width&&a.height==height&&a.format==format&&a.source.size()==bytes&&
           !std::memcmp(a.source.data(),payload,bytes))return &a.image;
    return nullptr;
}
const Image* Font(const char* name) {
    if(!name)return nullptr;
    for(unsigned i=0;i<std::size(kFonts);++i)
        if(!std::strcmp(name,kFonts[i])&&store.fonts[i]!=kMissing)return &store.assets[store.fonts[i]].image;
    return nullptr;
}
const Image* Buttons(){return store.buttons==kMissing?nullptr:&store.assets[store.buttons].image;}
const Image* Hud(size_t index) {
    if(index>=store.assets.size()||!store.assets[index].hud)return nullptr;
    return &store.assets[index].image;
}
const Image* Weapon(const char* name,bool hd) {
    if(!name)return nullptr;
    for(unsigned i=0;i<std::size(kWeaponNames);++i)if(!std::strcmp(name,kWeaponNames[i])) {
        const auto index=store.weapons[i];if(index==kMissing)return nullptr;
        const auto& asset=store.assets[index];return hd?&asset.image:&asset.original_weapon;
    }
    return nullptr;
}
bool Ready(){return !store.assets.empty();}
Statistics Stats(){return store.stats;}
}
