#include "xbe_coop_preview_assets.h"
#include "xbe_coop.h"
#include "native/archive_reader/archive_reader.h"
#include "native/animation_binding.h"
#include "native/model_pose.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string_view>
#include <vector>
#include <xmmintrin.h>

#define CHECK(value) do{if(!(value)){std::cerr<<"Failed line "<<__LINE__<<": " #value "\n";std::exit(1);}}while(0)
static UCArchiveBytes ReadAsset(UCArchive* archive,std::string_view suffix){
    UCArchiveBytes bytes{};
    for(size_t i=0;i<uc_archive_count(archive);++i){
        const auto* name=reinterpret_cast<const char*>(uc_archive_entry(archive,i)->name);
        if(!std::string_view(name).ends_with(suffix))continue;
        CHECK(!bytes.data&&uc_archive_read(archive,i,UC_AR_LOCAL_PAYLOAD,&bytes)==UC_AR_OK);
    }
    CHECK(bytes.data);return bytes;
}

static void CheckPairedAttachments(const std::filesystem::path& game){
    using namespace trial_coop;
    constexpr const char* originals[]={"cha_multiplayer_tzero_skin.amf","cha_multiplayer_avenger_skin.amf",
        "cha_multiplayer_banger_skin.amf","cha_multiplayer_magnum_skin.amf","cha_multiplayer_prophet_skin.amf"};
    static_assert(std::size(originals)==FirstSkin&&CharacterCount==42);
    UCArchive* common=nullptr;
    CHECK(uc_archive_open((game/"coopcharacters.lst").string().c_str(),&common)==UC_AR_OK);
    auto tmpl=ReadAsset(common,"cca_multiplayer_thirdperson_template.sttxt");
    UCAnimationTemplate skeleton{};
    CHECK(uc_animation_template_load(tmpl.data,tmpl.size,&skeleton)==UC_ANIMATION_OK);
    uc_archive_bytes_free(&tmpl);
    std::vector<UCAnimationSample> clips;
    clips.reserve(70);
    for(size_t j=0;j<uc_archive_count(common);++j){
        std::string_view name(reinterpret_cast<const char*>(uc_archive_entry(common,j)->name));
        if(!name.ends_with(".kfa"))continue;
        UCArchiveBytes bytes{};
        CHECK(uc_archive_read(common,j,UC_AR_LOCAL_PAYLOAD,&bytes)==UC_AR_OK);
        auto& sample=clips.emplace_back();
        CHECK(uc_animation_sample_load(bytes.data,bytes.size,&sample)==UC_ANIMATION_OK&&sample.clip.key_count);
        uc_archive_bytes_free(&bytes);
    }
    CHECK(clips.size()==70);
    for(unsigned i=0;i<CharacterCount;++i){
        const auto* skin=i<FirstSkin?nullptr:&Skins[i-FirstSkin];
        UCArchive* source=common;
        if(skin)CHECK(uc_archive_open((game/(std::string(skin->archive)+".lst")).string().c_str(),&source)==UC_AR_OK);
        auto bytes=ReadAsset(source,skin?skin->model:originals[i]);
        UCModel body{};UCAnimationBinding pose{};
        CHECK(uc_model_load(bytes.data,bytes.size,&body)==UC_MODEL_OK&&body.bone_count==73);
        uc_archive_bytes_free(&bytes);if(skin)uc_archive_close(source);
        CHECK(uc_animation_binding_init(&body,&skeleton,&pose)==UC_ANIMATION_OK);
        // B5630 looks up the actual AMF names. The shared template can name a disabled slot.
        for(unsigned socket:{46u,47u}){
            const unsigned hand=socket==46?26:12;
            const auto& bone=body.bones[socket];
            CHECK(std::memcmp(bone.source_metadata+4,socket==46?"gundummy":"gundummy2",socket==46?9:10)==0);
            CHECK(bone.parent==hand&&pose.skeleton.enabled[socket]&&pose.skeleton.enabled[hand]);
        }
        constexpr float identity[]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        UCAnimationBlendMath exact{};
        for(auto& sample:clips){
            uc_animation_sample_reset(&sample);
            for(unsigned key:{0u,(sample.clip.key_count-1)/2}){
                CHECK(uc_animation_binding_sample(&pose,&sample,&exact,sample.clip.key_times[key],1,1)==UC_ANIMATION_OK);
                CHECK(sample.fraction==0);
                float world[73][16]{},linked[73][16]{};uint8_t visited[73]{};
                CHECK(body.source_header[73]&&uc_model_pose_world(&body,pose.local,identity,world)==UC_POSE_OK);
                // The sibling chain must reach the same hand attachments as parent-order traversal.
                auto tree=body;tree.source_header[73]=0;
                CHECK(uc_model_pose_world_partial(&tree,pose.local,identity,linked,visited)==UC_POSE_OK);
                for(unsigned socket:{46u,47u}){
                    CHECK(visited[socket]&&world[socket][15]==1);
                    CHECK(std::memcmp(world[socket],linked[socket],sizeof world[socket])==0);
                }
            }
        }
        uc_animation_binding_free(&pose);uc_model_free(&body);
    }
    for(auto& sample:clips)uc_animation_sample_free(&sample);
    uc_animation_template_free(&skeleton);uc_archive_close(common);
    std::cout<<"PASS paired attachments on all 42 bodies with all 70 multiplayer animation clips\n";
}

int main(int argc,char** argv){
    using namespace trial_coop_preview;
    CHECK(argc==2||argc==3);const std::filesystem::path game=argv[1];
    if(argc==3){
        CHECK(std::string(argv[2])=="--reject");Model model;model.radius=123;model.vertices.resize(1);std::string error;
        const unsigned previous=_mm_getcsr();_mm_setcsr(previous|0x6000);const unsigned requested=_mm_getcsr();
        CHECK(!Load(game,0,model,error));CHECK(_mm_getcsr()==requested);_mm_setcsr(previous);
        CHECK(model.radius==123&&model.vertices.size()==1&&!error.empty());std::cout<<"REJECT "<<error<<"\n";return 0;
    }
    constexpr unsigned expected_triangles[]={6011,5924,6136,6771,6285,4704,5988,5775,5446,5446,5178,4943,5433,5101,4948,5233,5838,5173,4608,5091,5009,5318,5122,4804,6129,5838,6634,7107,6770,6695,5839,7147,6069,6296,5842,5837,5856,5743,5870,5583,5839,6728};
    constexpr unsigned expected_images[]={11,13,11,12,13,10,11,15,13,13,9,8,12,7,8,9,10,9,6,9,7,11,10,9,12,12,13,15,12,13,11,17,13,13,10,10,10,11,10,12,11,13};
    constexpr unsigned expected_alpha_low[]={1302,0,0,0,2778,3168,1452,1302},expected_alpha_high[]={9510,0,0,0,4044,3184,3591,9510};
    CheckPairedAttachments(game);
    size_t total_bytes=0;
    for(unsigned character=0;character<42;++character){
        Model model;std::string error;const unsigned fp=_mm_getcsr();
        if(!Load(game,character,model,error)){std::cerr<<"FAIL "<<character<<" "<<error<<"\n";return 1;}
        CHECK(error.empty()&&_mm_getcsr()==fp);
        CHECK(model.triangles.size()==expected_triangles[character]+2422);
        CHECK(model.vertices.size()==model.triangles.size()*3);
        CHECK(model.images.size()==expected_images[character]+1);
        std::vector<size_t> material_triangles(model.images.size());
        size_t alpha_low=0,alpha_high=0,colors=0,pixels=0;float low[3]{INFINITY,INFINITY,INFINITY},high[3]{-INFINITY,-INFINITY,-INFINITY};
        for(const auto& v:model.vertices){
            for(unsigned k=0;k<3;++k){CHECK(std::isfinite(v.position[k]));low[k]=std::min(low[k],v.position[k]);high[k]=std::max(high[k],v.position[k]);}
            float norm=0;for(float n:v.normal){CHECK(std::isfinite(n));norm+=n*n;}CHECK(std::abs(norm-1)<.001f);
            for(float uv:v.uv)CHECK(std::isfinite(uv)&&uv>=0&&uv<=1);
        }
        // The combined standing/lowered idle must not retain the bind T-pose.
        CHECK(high[1]-low[1]>(high[0]-low[0])*1.4f);
        // The original pistol belongs beside the raised hands, muzzle up;
        // omitting 21B0D0's basis conversion points it back through the face.
        float gun_low[3]{INFINITY,INFINITY,INFINITY},gun_high[3]{-INFINITY,-INFINITY,-INFINITY};
        for(size_t i=expected_triangles[character]*3;i<model.vertices.size();++i)
            for(unsigned k=0;k<3;++k){const auto p=model.vertices[i].position[k];gun_low[k]=std::min(gun_low[k],p);gun_high[k]=std::max(gun_high[k],p);}
        CHECK(gun_high[1]-gun_low[1]>gun_high[0]-gun_low[0]);
        CHECK(gun_high[1]-gun_low[1]>gun_high[2]-gun_low[2]);
        CHECK(gun_low[1]>low[1]+(high[1]-low[1])*.65f&&gun_high[1]<high[1]);
        for(const auto& t:model.triangles){
            CHECK(t.image<model.images.size());++material_triangles[t.image];
            for(auto i:t.indices)CHECK(i<model.vertices.size());
        }
        for(auto count:material_triangles)CHECK(count>0);
        CHECK(material_triangles.back()==2422);
        for(size_t i=expected_triangles[character];i<model.triangles.size();++i)CHECK(model.triangles[i].image==model.images.size()-1);
        for(size_t i=3;i<model.images.back().rgba.size();i+=4)CHECK(model.images.back().rgba[i]==255);
        for(const auto& image:model.images){
            CHECK(image.width&&image.height&&image.width<=MaxImageDimension&&image.height<=MaxImageDimension);
            CHECK(image.rgba.size()==size_t(image.width)*image.height*4);pixels+=image.rgba.size();
            for(size_t i=0;i<image.rgba.size();i+=4){
                colors+=image.rgba[i]!=image.rgba[i+1]||image.rgba[i+1]!=image.rgba[i+2];
                const auto alpha=image.rgba[i+3];alpha_low+=alpha>0&&alpha<127;alpha_high+=alpha>=127&&alpha<255;
            }
        }
        // Original wrapped textures retain fractional alpha on both sides of127.
        if(character<8)CHECK(alpha_low==expected_alpha_low[character]&&alpha_high==expected_alpha_high[character]);
        CHECK(colors>1000);total_bytes+=pixels;
        const auto old_vertices=model.vertices.size();const auto old_radius=model.radius;
        CHECK(!Load(game,42,model,error)&&!error.empty());CHECK(model.vertices.size()==old_vertices&&model.radius==old_radius);
        CHECK(!Load(game/"missing-preview-archive",0,model,error));CHECK(model.vertices.size()==old_vertices&&model.radius==old_radius);
        std::cout<<"character="<<character<<" vertices="<<model.vertices.size()<<" triangles="<<model.triangles.size()
                 <<" fractional_alpha_low="<<alpha_low<<" fractional_alpha_high="<<alpha_high<<" image_bytes="<<pixels<<" extent="<<high[0]-low[0]<<","<<high[1]-low[1]<<","<<high[2]-low[2]<<"\n";
    }
    CHECK(total_bytes<8*1024*1024*4);std::cout<<"PASS all 42 original bodies with attached pistols; normalized wrapped UVs; exact-key Stand; total_image_bytes="<<total_bytes<<"\n";
}
