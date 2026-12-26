// Render into the existing 128-pixel BGRA tiles on little-endian Linux.
namespace {
struct Tile {
    cairo_surface_t* surface;
    cairo_t* ctx;
    Tile(uint32_t* pixels,int w=128,int h=128)
        : surface(cairo_image_surface_create_for_data(reinterpret_cast<unsigned char*>(pixels),
                  CAIRO_FORMAT_ARGB32,w,h,4*w)),ctx(cairo_create(surface)) {
        cairo_set_line_width(ctx,3);
    }
    ~Tile(){cairo_destroy(ctx);cairo_surface_flush(surface);cairo_surface_destroy(surface);}
    void line(int x,int y,int a,int b) {
        cairo_move_to(ctx,x,y);cairo_line_to(ctx,a,b);cairo_stroke(ctx);
    }
    void text(const char* value,double mid,double max_width,double size) {
        cairo_select_font_face(ctx,"sans-serif",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(ctx,size);
        cairo_text_extents_t metrics{};
        cairo_text_extents(ctx,value,&metrics);
        if(metrics.width>max_width){
            cairo_set_font_size(ctx,size*max_width/metrics.width);
            cairo_text_extents(ctx,value,&metrics);
        }
        cairo_move_to(ctx,mid-metrics.x_bearing-metrics.width/2,63-metrics.y_bearing-metrics.height/2);
        cairo_show_text(ctx,value);
    }
    void icon(unsigned source,const char* label) {
        const bool mouse=source==1||source==2||(source>=4&&source<=6)||source>=256;
        cairo_set_source_rgb(ctx,.12,.14,.15);
        cairo_set_line_join(ctx,CAIRO_LINE_JOIN_ROUND);
        if(mouse) {
            cairo_arc(ctx,64,39,31,M_PI,2*M_PI);
            cairo_arc(ctx,64,87,31,0,M_PI);
            cairo_close_path(ctx);
        } else cairo_rectangle(ctx,7,16,114,96);
        cairo_fill_preserve(ctx);cairo_set_source_rgb(ctx,.91,.90,.78);cairo_stroke(ctx);
        if(mouse){
            line(33,48,95,48);line(64,10,64,47);
            if(source==1||source==2||source==4||source>=256){
                cairo_rectangle(ctx,source==1?39:source==2?68:58,22,source<=2?20:12,20);
                cairo_fill(ctx);
            }
            if(source>=256){
                int y=source==256?60:97, end=source==256?71:86;
                line(64,60,64,97);line(64,y,54,end);line(64,y,74,end);
            }else if(source==5||source==6)text(source==5?"4":"5",64,45,26);
        }else{
            line(13,104,114,104);line(114,25,114,104);
            text(label,64,96,62);
        }
    }
};
}
int native_hud_keycap(uint32_t* pixels,unsigned key,const char* label,const char* caption) {
    const int width=caption?384:128;
    std::memset(pixels,0,width*128*4);
    Tile tile(pixels,width);
    tile.icon(key,label);
    if(caption)tile.text(caption,256,237,48);
    return cairo_status(tile.ctx)==CAIRO_STATUS_SUCCESS;
}
static uint32_t* pc_hud_pixels(unsigned id,const unsigned* bindings,char labels[13][64],long dx,long dy,
                              unsigned direction,int held,unsigned* w,unsigned* h,const uc_hd_ui::Image* hd) {
    *w=id==1?128:256;*h=id==1?4096:256;
    auto* image=static_cast<uint32_t*>(std::calloc(size_t(*w)* *h,4));
    if(!image)return nullptr;
    if(id==1){
        if(hd)std::memcpy(image,hd->bgra.data(),hd->bgra.size());
        else for(unsigned y=0;y<4096;y++)for(unsigned x=0;x<128;x++)
            image[y*128+x]=pc_hud_buttons_pixels[(y/4)*32+x/4];
        for(int row=0;row<32;row++){
            int a=(row==14||row==19||row==20)&&labels[12][0]?12:pc_hud_actions[row];
            if(a<0)continue;
            auto* dst=image+row*128*128;
            std::memset(dst,0,128*128*4);
            Tile tile(dst);
            if(row==14&&a==12){
                cairo_translate(tile.ctx,24,24);cairo_scale(tile.ctx,.625,.625);
                tile.icon(bindings[a],labels[a]);cairo_identity_matrix(tile.ctx);
                tile.line(22,52,10,64);tile.line(10,64,22,76);
                tile.line(106,52,118,64);tile.line(118,64,106,76);
            }else tile.icon(bindings[a],labels[a]);
        }
    }else{
        Tile tile(image,256,256);
        cairo_translate(tile.ctx,64,64);tile.icon(bindings[12],labels[12]);
        cairo_identity_matrix(tile.ctx);cairo_set_line_width(tile.ctx,5);
        for(int i=0;i<4;++i){
            tile.line(111,39,128,22);tile.line(128,22,145,39);
            cairo_translate(tile.ctx,256,0);cairo_rotate(tile.ctx,M_PI_2);
        }
        double scale=60/fmax(60,fmax(fabs(double(dx)),fabs(double(dy))));
        if(held){
            int x=128+int(dx*scale),y=128+int(dy*scale);
            tile.line(128,128,x,y);cairo_arc(tile.ctx,x,y,8,0,2*M_PI);cairo_fill(tile.ctx);
        }
        if(direction){
            cairo_arc(tile.ctx,direction==4?56:direction==8?200:128,
                      direction==1?56:direction==2?200:128,13,0,2*M_PI);cairo_stroke(tile.ctx);
        }
    }
    return image;
}
static void TrialMenuNavigationArtwork(uint32_t* image,const TrialPromptInput& input){
    if(!input.navigation_labels[0][0]||input.controller)return;
    std::vector<uint32_t> pixels(4*128*128);
    for(unsigned i=0;i<4;++i)
        native_hud_keycap(pixels.data()+i*128*128,input.navigation_bindings[i],input.navigation_labels[i],nullptr);
