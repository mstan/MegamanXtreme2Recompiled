#include "mmx2_adaptive.h"
#include "mmx2_mods.h"
#include "mmx2_camera.h"
#include "gb_custom_view.h"
#include "gb_snapshot.h"
#include "gbrt.h"
#include "ppu.h"
#include "debug_server.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mmx2_map.h"

#define MAX_SPRITES 1024
typedef struct { int x,y; uint8_t tile,attr; } Sprite;
typedef struct {
    GBContext *ctx;
    int valid, bank, cx, cy, left, frame, count, build_count, camera_width;
    int bound_left,bound_right,spawn_left,spawn_right,previous_left,previous_right;
    unsigned captures, rescues,spawn_scans,spawn_reads;
    uint8_t vram[0x4000], bg[64], obj[64], lcdc, wx, wy;
    Sprite sprite[MAX_SPRITES], build[MAX_SPRITES];
    uint8_t owned[40], build_owned[40], oam[160];
    uint8_t opaque[GB_CUSTOM_FRAME_SIZE], priority[GB_CUSTOM_FRAME_SIZE];
} Mmx2AdaptiveState;
static Mmx2AdaptiveState s;

/* Actor captures and the previous spawn rectangle affect the next guest
 * frame. Keep them in the same snapshot as guest RAM, without the context
 * pointer, rendering scratch planes or process-lifetime diagnostics. */
#define MMX2_STATE_OFFSET offsetof(Mmx2AdaptiveState, valid)
#define MMX2_STATE_BYTES (offsetof(Mmx2AdaptiveState, opaque) - MMX2_STATE_OFFSET)
static size_t state_size(GBContext *ctx) { (void)ctx; return sizeof(MMX2ModSettings) + MMX2_STATE_BYTES; }
static bool state_save(GBContext *ctx, void *data, size_t size) {
    (void)ctx;
    if (size != state_size(ctx)) return false;
    memcpy(data, mmx2_mod_settings(), sizeof(MMX2ModSettings));
    memcpy((uint8_t*)data + sizeof(MMX2ModSettings), (uint8_t*)&s + MMX2_STATE_OFFSET, MMX2_STATE_BYTES);
    return true;
}
static int state_int(const void *data, size_t member) {
    int value;
    memcpy(&value, (const uint8_t*)data + sizeof(MMX2ModSettings) + member - MMX2_STATE_OFFSET, sizeof(value));
    return value;
}
static bool state_validate(GBContext *ctx, const void *data, size_t size) {
    if (size != state_size(ctx) || memcmp(data, mmx2_mod_settings(), sizeof(MMX2ModSettings))) return false;
    int count = state_int(data, offsetof(Mmx2AdaptiveState, count));
    int building = state_int(data, offsetof(Mmx2AdaptiveState, build_count));
    return count >= 0 && count <= MAX_SPRITES && building >= 0 && building <= MAX_SPRITES;
}
static void state_restore(GBContext *ctx, const void *data, size_t size) {
    (void)size;
    unsigned captures=s.captures, rescues=s.rescues, scans=s.spawn_scans, reads=s.spawn_reads;
    memcpy((uint8_t*)&s + MMX2_STATE_OFFSET, (const uint8_t*)data + sizeof(MMX2ModSettings), MMX2_STATE_BYTES);
    s.ctx=ctx;
    s.captures=captures; s.rescues=rescues; s.spawn_scans=scans; s.spawn_reads=reads;
}
static const GBSnapshotExtension snapshot_extension = {
    "mmx2-adaptive", 2, state_size, state_save, state_validate, state_restore
};

/* Presentation inspection never goes through the emulated bus or advances time. */
static uint8_t peek(GBContext *ctx, unsigned a) {
    a&=65535;
    if (a<0x4000) return ctx->rom && a<ctx->rom_size ? ctx->rom[a]:0;
    if (a<0x8000) { unsigned o=ctx->rom_bank*0x4000+a-0x4000; return ctx->rom && o<ctx->rom_size?ctx->rom[o]:0; }
    if (a>=0xa000 && a<0xc000) { unsigned o=ctx->ram_bank*0x2000+a-0xa000; return ctx->eram && o<ctx->eram_size?ctx->eram[o]:0; }
    if (a>=0xc000 && a<0xd000) return ctx->wram[a-0xc000];
    if (a>=0xd000 && a<0xe000) return ctx->wram[ctx->wram_bank*0x1000+a-0xd000];
    if (a>=0xff80 && a<0xffff) return ctx->hram[a-0xff80];
    return 0;
}
static int word(GBContext *ctx,unsigned a) { return peek(ctx,a)|(peek(ctx,a+1)<<8); }
static uint8_t bank_byte(GBContext *ctx,int bank,int a) {
    unsigned o=bank*0x4000u+(unsigned)(a-0x4000);
    return a>=0x4000&&a<0x8000&&o<ctx->rom_size?ctx->rom[o]:0;
}
static void capture_actor(GBContext *ctx) {
    int page=peek(ctx,0xffa2),base=page<<8;
    if(page<0xa0||page>=0xe0)return;
    int bank=peek(ctx,base+0x14),animation=word(ctx,base+0x12);
    if(!animation)return;
    int ptr=bank_byte(ctx,bank,animation)|(bank_byte(ctx,bank,animation+1)<<8);
    if(!bank_byte(ctx,bank,ptr))return;
    int x=word(ctx,base+8)-8,y=word(ctx,base+5)-16;
    int flip=peek(ctx,base+0xf)&0x40,flash=peek(ctx,base+0x45)>0;
    int slot=peek(ctx,0xcad5)/4,emitted=!peek(ctx,0xcad6);
    for(int n=0;n<128;n++) {
        int dy=(int8_t)bank_byte(ctx,bank,ptr+2+n*4);
        if(dy==127)break;
        int dx=(int8_t)bank_byte(ctx,bank,ptr+3+n*4);
        if(s.build_count<MAX_SPRITES) {
            Sprite *sp=&s.build[s.build_count++];sp->x=x+(flip?8-dx:dx);sp->y=y+dy;
            sp->tile=bank_byte(ctx,bank,ptr+4+n*4);
            sp->attr=bank_byte(ctx,bank,ptr+5+n*4);
            if(flash)sp->attr|=0x13;
            if(flip)sp->attr^=0x20;
            s.captures++;
        }
        if(emitted&&slot<40)s.build_owned[slot]=1;
        slot=(slot+1)&63;
    }
}
static uint32_t color(const uint8_t *palette,int i) {
    int c=palette[i*2]|(palette[i*2+1]<<8);
    return 0xff000000u|((c&31)*255/31<<16)|(((c>>5)&31)*255/31<<8)|(((c>>10)&31)*255/31);
}
static int view_left(int cx,int width) {
    if(s.valid && width==s.camera_width)return s.left+cx-s.cx;
    return mmx2_camera_target(cx,width,s.bound_left,s.bound_right);
}
static uint8_t read_override(GBContext *ctx,uint16_t address,uint8_t value) {
    if(!s.valid||gb_custom_width<=160)return value;
    unsigned pc=ctx->pc;
    if(address==0xca08 && getenv("MMX2_ADAPTIVE_TRACE")) {
        static unsigned seen[128],count;unsigned key=(ctx->rom_bank<<16)|pc,i;
        for(i=0;i<count;i++)if(seen[i]==key)break;
        if(i==count && count<128){seen[count++]=key;fprintf(stderr,"[READ-CAMERA] %02X:%04X d=%02X hl=%04X\n",ctx->rom_bank,pc,ctx->d,ctx->hl);}
    }
    if(address==0xca08||address==0xca09) {
        int guard=0,test=0;
        if(pc==0x34e0||pc==0x34e6){guard=64;test=1;}
        if(pc==0x3530||pc==0x3536||pc==0x2797||pc==0x279b)test=1;
        if(pc==0x3570||pc==0x3576){guard=144;test=1;}
        if(test && ctx->d>=0xa0&&ctx->d<0xe0) {
            int camera=word(ctx,0xca08),x=word(ctx,(ctx->d<<8)+8);
            int left=view_left(camera,gb_custom_width);
            int native_rel=(int16_t)(x-camera);
            int inside=x>=left-guard&&x<left+gb_custom_width+guard;
            int old_inside=guard==64?(native_rel>=-64&&native_rel<248):guard==144?(native_rel>=-144&&native_rel<328):(native_rel>=0&&native_rel<160);
            if(inside!=old_inside) {
                unsigned virtual_camera=(unsigned)(inside?x:x-512)&65535;
                s.rescues++;
                return address==0xca08?(uint8_t)virtual_camera:(uint8_t)(virtual_camera>>8);
            }
        }
    }
    if(ctx->rom_bank!=0x3d)return value;
    if(address==0xca08&&(pc==0x44d4||pc==0x44d5)) {
        int camera=word(ctx,0xca08),left=view_left(camera,gb_custom_width);
        s.spawn_left=camera-left;s.spawn_right=left+gb_custom_width-(camera+160);s.spawn_scans++;
    }
    if(address==0xca05&&pc==0x4551) {
        s.previous_left=s.spawn_left;s.previous_right=s.spawn_right;
    }
    if(address<0x4000||address>=0x8000)return value;
    int high=0,shift=0,match=1;
    switch(pc) {
        case 0x4555:case 0x4556:shift=-s.spawn_right;break;
        case 0x4557:case 0x4558:shift=-s.spawn_right;high=1;break;
        case 0x4570:case 0x4571:shift=s.spawn_left;break;
        case 0x4572:case 0x4573:shift=s.spawn_left;high=1;break;
        case 0x469b:case 0x469c:shift=-s.previous_right;break;
        case 0x469d:case 0x469e:shift=-s.previous_right;high=1;break;
        case 0x46bf:case 0x46c0:shift=s.previous_left;break;
        case 0x46c1:case 0x46c2:shift=s.previous_left;high=1;break;
        default:match=0;
    }
    if(match) {
        unsigned original=word(ctx,address-(high?1:0));
        unsigned adjusted=(original+shift)&65535;s.spawn_reads++;
        return high?(uint8_t)(adjusted>>8):(uint8_t)adjusted;
    }
    return value;
}
static uint8_t draw_bound(GBContext *ctx,uint8_t bank,uint16_t pc,uint8_t original) {
    if(!s.valid||bank||gb_custom_width<=160)return original;
    int camera=word(ctx,0xca08),left=view_left(camera,gb_custom_width);
    int bias=32+camera-left;
    int extent=gb_custom_width+88; /* original draw guard: -32 .. +216 */
    switch(pc) {
        case 0x35e9:return (uint8_t)bias;
        case 0x35ed:return (uint8_t)((uint16_t)bias>>8);
        case 0x35f1:return (uint8_t)extent;
        case 0x35f4:return (uint8_t)((uint16_t)extent>>8);
        default:return original;
    }
}
static void capture(GBContext *ctx,uint16_t address) {
    if(s.valid&&address==0xcad6&&ctx->pc==0x1c39){capture_actor(ctx);return;}
    if (address!=0xcb80 || (ctx->pc!=0x1326 && ctx->pc!=0x1399) || !s.valid) return;
    int ptr=ctx->hl, count=peek(ctx,ptr++), slot=ctx->c/4;
    if (!count || count>64) return;
    int raw=peek(ctx,0xcb80), ry=peek(ctx,0xcb82);
    int cx=word(ctx,0xca08),cy=word(ctx,0xca05), page=peek(ctx,0xffa2);
    int rx=raw;
    if (page>=0xa0 && page<0xe0) {
        int expected=(int16_t)(word(ctx,(page<<8)+8)-cx)+8;
        int delta=(int8_t)(raw-(uint8_t)expected);
        if (delta>=-64 && delta<=64) rx=expected+delta;
    }
    int alternate=ctx->pc==0x1399;
    int flip=peek(ctx,alternate?0xffcc:0xc16b)!=0;
    int tile_add=peek(ctx,0xffc8)+0x40+(alternate?peek(ctx,0xffb0):0);
    ptr++; /* header byte skipped by both ROM emitters */
    for (int n=0;n<count;n++,ptr+=4) {
        int dy=(int8_t)peek(ctx,ptr),dx=(int8_t)peek(ctx,ptr+1);
        if (!alternate && dy==127) break;
        if (s.build_count<MAX_SPRITES) {
            Sprite *sp=&s.build[s.build_count++];
            sp->x=cx+rx-8+(flip?8-dx:dx);
            sp->y=cy+(int)((uint8_t)(ry+dy))-16;
            sp->tile=(uint8_t)(peek(ctx,ptr+2)+tile_add);
            sp->attr=(peek(ctx,ptr+3)^(flip?0x20:0))|8;
            s.captures++;
        }
        if (slot>=0 && slot<40) s.build_owned[slot]=1;
        slot=(slot+1)&63;
    }
}
/* A pause/menu can retain the stage bank and camera limits while replacing
 * VRAM with font tiles. Prove that the native scrolling map still belongs to
 * the world before composing it across the extended view. */
static int map_matches_native(GBContext *ctx) {
    int matches=0;
    for(int y=16;y<=80;y+=32)for(int x=32;x<=128;x+=32) {
        int wx=s.cx+x,wy=s.cy+y;uint8_t tiles[4],attrs[4];
        if(wx<0||wy<0||!mmx2_bg_block(ctx,s.bank,wx>>4,wy>>4,tiles,attrs))continue;
        int q=((wy&8)?2:0)+((wx&8)?1:0);
        int a=0x1800+((wy>>3)&31)*32+((wx>>3)&31);
        if(s.vram[a]==tiles[q]&&s.vram[0x2000+a]==attrs[q])matches++;
    }
    return matches>=10;
}
static void snapshot(GBContext *ctx) {
    GBPPU *p=(GBPPU*)ctx->ppu;
    MMX2CameraFrame before={s.left,s.cx,s.cy,s.bank,s.camera_width,s.valid};
    s.ctx=ctx;s.frame++;
    s.cx=word(ctx,0xca08);s.cy=word(ctx,0xca05);s.bank=peek(ctx,0xcaba);
    /* 01:446A and 01:44B5 clamp the native camera to CA40 / CA0D. */
    s.bound_left=word(ctx,0xca0d);s.bound_right=word(ctx,0xca40)+160;
    /* Match the camera uploaded by the game, rather than next-frame logic. */
    s.cx+=(int8_t)(p->scx-(uint8_t)s.cx);
    s.cy+=(int8_t)(p->scy-(uint8_t)s.cy);
    s.lcdc=p->lcdc;s.wx=p->wx;s.wy=p->wy;
    s.valid=s.bank>0 && s.bank<(int)(ctx->rom_size/0x4000) && !(p->lcdc&LCDC_BG_TILEMAP) && s.bound_right>s.bound_left;
    memcpy(s.vram,ctx->vram,sizeof s.vram);
    if(s.valid&&!map_matches_native(ctx))s.valid=0;
    MMX2CameraFrame now={0,s.cx,s.cy,s.bank,gb_custom_width,s.valid};
    int target=mmx2_camera_target(s.cx,now.width,s.bound_left,s.bound_right);
    s.left=mmx2_camera_advance(before,now,target);
    s.camera_width=now.width;
    memcpy(s.bg,p->bg_palette_ram,64);memcpy(s.obj,p->obj_palette_ram,64);
    memcpy(s.oam,ctx->oam,160);
    if (s.build_count) {
        s.count=s.build_count; memcpy(s.sprite,s.build,s.count*sizeof(Sprite));
        memcpy(s.owned,s.build_owned,40);
    }
    s.build_count=0;memset(s.build_owned,0,40);
    if (!s.valid) {s.count=0;memset(s.owned,0,40);}
    if (getenv("MMX2_ADAPTIVE_TRACE") && s.frame%120==0) {
        fprintf(stderr,"[ADAPTIVE] frame=%d valid=%d bank=%02X camera=%d,%d bounds=%d..%d sprites=%d captures=%u rescues=%u scans=%u reads=%u\n",s.frame,s.valid,s.bank,s.cx,s.cy,s.bound_left,s.bound_right,s.count,s.captures,s.rescues,s.spawn_scans,s.spawn_reads);
    }
    const char *dump=getenv("MMX2_ADAPTIVE_DUMP");
    if (dump && s.frame==atoi(dump)) {
        FILE *f=fopen("logs/snapshot.bin","wb"); if(f){fwrite(ctx->wram,1,0x8000,f);fwrite(ctx->vram,1,0x4000,f);fwrite(ctx->eram,1,ctx->eram_size,f);fclose(f);}
    }
}
static void draw_sprite(uint32_t *out,int width,int left,Sprite sp) {
    int h=(s.lcdc&LCDC_OBJ_SIZE)?16:8;
    if(h==16)sp.tile&=0xfe;
    for(int y=0;y<h;y++)for(int x=0;x<8;x++) {
        int sx=sp.x-left+x,sy=sp.y-s.cy+y;
        if(sx<0||sx>=width||sy<0||sy>=144||sp.x+x<s.bound_left||sp.x+x>=s.bound_right)continue;
        int py=(sp.attr&0x40)?h-1-y:y,px=(sp.attr&0x20)?x:7-x;
        int a=((sp.attr&8)?0x2000:0)+sp.tile*16+py*2;
        int c=((s.vram[a]>>px)&1)|(((s.vram[a+1]>>px)&1)<<1),o=sy*width+sx;
        if(c && (!(s.lcdc&1)||!s.opaque[o]||(!(sp.attr&0x80)&&!s.priority[o])))out[o]=color(s.obj,(sp.attr&7)*4+c);
    }
}
static int render(GBContext *ctx,uint32_t *out,int width,const uint32_t *native) {
    int left=view_left(s.cx,width);
    if(!s.valid||!ctx->rom||width<=160)return 0;
    uint32_t bg_colors[32];for(int i=0;i<32;i++)bg_colors[i]=color(s.bg,i);
    for(int y=0;y<144;y++) {
      int cached_mx=-1,block_valid=0;uint8_t tiles[4],attrs[4];
      for(int x=0;x<width;x++) {
        int wx=left+x,wy=s.cy+y,o=y*width+x,c=0;uint8_t attr=0;
        if(wx>=s.bound_left&&wx<s.bound_right&&wy>=0) {
          if((wx>>4)!=cached_mx) {cached_mx=wx>>4;block_valid=mmx2_bg_block(ctx,s.bank,cached_mx,wy>>4,tiles,attrs);}
          if(block_valid) {
            int q=((wy&8)?2:0)+((wx&8)?1:0);attr=attrs[q];
            int t=tiles[q],ty=wy&7,tx=wx&7;
            if(attr&0x40)ty=7-ty;if(attr&0x20)tx=7-tx;
            int a=((attr&8)?0x2000:0)+((s.lcdc&0x10)?t*16:0x1000+(int8_t)t*16)+ty*2;
            c=((s.vram[a]>>(7-tx))&1)|(((s.vram[a+1]>>(7-tx))&1)<<1);
          }
        }
        out[o]=(wx<s.bound_left||wx>=s.bound_right)?0xff000000u:bg_colors[(attr&7)*4+c];s.opaque[o]=(uint8_t)c;s.priority[o]=attr&0x80;
      }
    }
    for(int i=39;i>=0;i--)if(!s.owned[i]){
        Sprite sp={s.cx+s.oam[i*4+1]-8,s.cy+s.oam[i*4]-16,s.oam[i*4+2],s.oam[i*4+3]};
        draw_sprite(out,width,left,sp);
    }
    for(int i=s.count-1;i>=0;i--) {
        Sprite sp=s.sprite[i];
        draw_sprite(out,width,left,sp);
    }
    /* Split the bottom HUD into left/right groups. Center other window UI,
     * preserving native window pixels and text transitions. */
    if((s.lcdc&LCDC_WINDOW_ENABLE)&&s.wy<144&&s.wx<167) {
        int start=s.wx>7?s.wx-7:0;
        for(int y=s.wy;y<144;y++) {
            for(int x=0;x<width;x++)out[y*width+x]=native[y*160+159];
            for(int x=start;x<160;x++) {
                int dst=s.wy==128?(x<64?x:width-160+x):(width-160)/2+x;
                out[y*width+dst]=native[y*160+x];
            }
        }
    }
    return 1;
}
static void reset(GBContext *ctx) {
    /* States made by the retired margin renderer can carry a wider PPU stride. */
    GBPPU *ppu=(GBPPU*)ctx->ppu;
    if(ppu->view_stride!=160)ppu_set_view_margins(ppu,0,0);
    s.valid=0;s.count=s.build_count=0;
    memset(s.owned,0,40);memset(s.build_owned,0,40);
    s.bound_left=word(ctx,0xca0d);s.bound_right=word(ctx,0xca40)+160;
    int camera=(peek(ctx,0xcbd0)<<8)|peek(ctx,0xcbd1);
    int left=view_left(camera,gb_custom_width);
    s.previous_left=camera-left;s.previous_right=left+gb_custom_width-camera-160;
}
void mmx2_adaptive_init(GBContext *ctx) {
    memset(&s,0,sizeof s);s.ctx=ctx;
    gb_snapshot_set_extension(NULL);
    gb_custom_render=NULL;gb_custom_snapshot=NULL;gb_custom_reset=NULL;
    gb_custom_read_tap=NULL;gb_custom_read_override=NULL;gbrt_imm_override_hook=NULL;
    gb_custom_requested_width=0;gb_custom_width=160;
    const MMX2ModSettings *mods=mmx2_mod_settings();
    if(!mods->widescreen)return;
    gb_snapshot_set_extension(&snapshot_extension);
    gb_custom_requested_width=mods->width;
    gb_custom_render=render;gb_custom_snapshot=snapshot;gb_custom_read_tap=capture;
    gb_custom_reset=reset;
    gb_custom_read_override=read_override;gbrt_imm_override_hook=draw_bound;
    fprintf(stderr,"[ADAPTIVE] custom renderer installed, width=%d\n",gb_custom_requested_width);
}
int mmx2_adaptive_debug(const char *cmd,int id,const char *json) {
    if(!strcmp(cmd,"mmx2_mod_state")) {
        gb_debug_server_send_fmt("{\"id\":%d,\"enabled\":%d,\"width\":%d}",id,gb_custom_render!=NULL,gb_custom_width);return 1;
    }
    if(!strcmp(cmd,"mmx2_buttons")) {
        const char *p=strstr(json,"\"buttons\"");unsigned mask=0;
        if(p&&(p=strchr(p,':')))mask=(unsigned)atoi(p+1);
        char script[80]="c0:",*q=script+3;
        const char keys[]="RLUDABTS";
        for(int i=0;i<8;i++)if(mask&(1u<<i))*q++=keys[i];
        if(!mask)*q++='-';strcpy(q,":4294967295");
        gb_platform_set_input_script(script);
        gb_debug_server_send_fmt("{\"id\":%d,\"ok\":true}",id);return 1;
    }
    if(!strcmp(cmd,"mmx2_save")||!strcmp(cmd,"mmx2_load")) {
        int ok=!strcmp(cmd,"mmx2_save")?gb_context_save_state_file(s.ctx,"logs/probe.state"):gb_context_load_state_file(s.ctx,"logs/probe.state");
        gb_debug_server_send_fmt("{\"id\":%d,\"ok\":%s}",id,ok?"true":"false");return 1;
    }
    if(!strcmp(cmd,"mmx2_width")) {
        const char *p=strstr(json,"\"width\"");int width=0;
        if(p&&(p=strchr(p,':')))width=atoi(p+1);
        if(width==-1||(width>=160&&width<=GB_CUSTOM_MAX_WIDTH))gb_custom_requested_width=width;
        gb_debug_server_send_fmt("{\"id\":%d,\"requested\":%d}",id,gb_custom_requested_width);return 1;
    }
    if(!strcmp(cmd,"mmx2_capture")) {
        static uint32_t pixels[GB_CUSTOM_FRAME_SIZE];
        const uint32_t *native=((GBPPU*)s.ctx->ppu)->rgb_framebuffer;
        if(!render(s.ctx,pixels,gb_custom_width,native)) {
            for(int i=0;i<gb_custom_width*144;i++)pixels[i]=0xff000000u;
            for(int y=0;y<144;y++)memcpy(pixels+y*gb_custom_width+(gb_custom_width-160)/2,native+y*160,160*sizeof(uint32_t));
        }
        FILE *f=fopen("logs/probe.ppm","wb");
        if(f) {fprintf(f,"P6\n%d 144\n255\n",gb_custom_width);for(int i=0;i<gb_custom_width*144;i++){uint8_t rgb[3]={(uint8_t)(pixels[i]>>16),(uint8_t)(pixels[i]>>8),(uint8_t)pixels[i]};fwrite(rgb,1,3,f);}fclose(f);}
        gb_debug_server_send_fmt("{\"id\":%d,\"ok\":%s}",id,f?"true":"false");return 1;
    }
    if(strcmp(cmd,"mmx2_view"))return 0;
    gb_debug_server_send_fmt("{\"id\":%d,\"valid\":%d,\"width\":%d,\"left\":%d,\"camera_x\":%d,\"camera_y\":%d,\"bank\":%d,\"sprites\":%d,\"captures\":%u,\"bounds\":[%d,%d],\"scans\":%u,\"rescues\":%u,\"frame\":%d}",id,s.valid,gb_custom_width,s.left,s.cx,s.cy,s.bank,s.count,s.captures,s.bound_left,s.bound_right,s.spawn_scans,s.rescues,s.frame);
    return 1;
}
