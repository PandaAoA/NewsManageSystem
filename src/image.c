#include "terminal.h"
#define _POSIX_C_SOURCE 200809L
#include "image.h"
#include "storage.h"
#include <stdlib.h>
#include <string.h>
#include <png.h>
#include <turbojpeg.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#include <shellapi.h>
#else
#include <sys/stat.h>
#include <spawn.h>
#include <sys/wait.h>
extern char **environ;
#endif

typedef struct { unsigned char *rgb; int w, h; } Picture;

/* 检查图片尺寸并分配像素空间 */
static bool allocate(Picture *p, unsigned w, unsigned h)
{
    if (!w || !h || w > 16000000u / h) return false;
    p->w = (int)w;
    p->h = (int)h;
    p->rgb = malloc((size_t)w*h*3);
    return p->rgb != NULL;
}

/* 读取 PNG 或 JPEG 图片 */
static bool load(const char *path, Picture *p)
{
    FILE *in = fopen(path, "rb");
    if (!in) return false;
    long length = fseek(in, 0, SEEK_END) ? -1 : ftell(in);
    rewind(in);
    unsigned char *bytes = length > 8 && length <= 16777216 ? malloc((size_t)length) : NULL;
    bool ok = bytes && fread(bytes, 1, (size_t)length, in) == (size_t)length;
    fclose(in);
    if (!ok) { free(bytes); return false; }
    ok = false;
    // 按文件头识别格式，两种图片都读成 RGB
    if (!png_sig_cmp(bytes, 0, 8)) {
        png_image img = {.version = PNG_IMAGE_VERSION};
        if (png_image_begin_read_from_memory(&img, bytes, (size_t)length) &&
            allocate(p, img.width, img.height)) {
            img.format = PNG_FORMAT_RGB;
            png_color bg = {255,255,255};
            ok = png_image_finish_read(&img, &bg, p->rgb, 0, NULL);
        }
        png_image_free(&img);
    } else if (bytes[0] == 255 && bytes[1] == 216) {
        tjhandle decoder = tjInitDecompress();
        int w,h,sub,space;
        if (decoder && !tjDecompressHeader3(decoder, bytes, length, &w,&h,&sub,&space)
            && allocate(p,w,h))
            ok = !tjDecompress2(decoder,bytes,length,p->rgb,w,0,h,TJPF_RGB,0);
        if (decoder) tjDestroy(decoder);
    }
    free(bytes);
    if (!ok) free(p->rgb);
    return ok;
}

/* 把像素数据写成 PNG 文件 */
static bool write_picture(FILE *out, const void *data)
{
    const Picture *p = data;
    png_image img = {.version=PNG_IMAGE_VERSION, .format=PNG_FORMAT_RGB,
                     .width=(unsigned)p->w, .height=(unsigned)p->h};
    bool ok = png_image_write_to_stdio(&img,out,0,p->rgb,0,NULL);
    png_image_free(&img);
    return ok;
}

/* 按新闻编号拼出图片路径 */
static void filename(char path[64], int id)
{
    snprintf(path,64,"images/%d.png",id);
}

/* 添加、更换或移除配图 */
bool attach_image(const App *app, int id, const char *source)
{
    const News *n = news_find(&app->news,id);
    if (!n || !(is_admin(app) || (can_submit(app) && n->author_id == app->current->id
                                && n->status != PUBLISHED))) return false;
    char path[64];
    filename(path,id);
    if (!strcmp(source,"-")) return remove(path) == 0;
    Picture p = {0};
    if (!load(source,&p)) return false;
#ifdef _WIN32
    _mkdir("images");
#else
    mkdir("images",0700);
#endif
    bool ok = save_file(path,write_picture,&p);
    free(p.rgb);
    return ok;
}

/* 在终端显示缩略图 */
bool preview_image(int id, bool color, int columns)
{
    char path[64];
    filename(path,id);
    Picture p = {0};
    if (!load(path,&p)) return false;
    ui_print("配图 %d × %d  [i] 查看大图\n",p.w,p.h);
    /* 字符高度约为宽度的两倍，缩略图的行数减半 */
    int w = columns > 64 ? 60 : (columns > 4 ? columns-2 : 1);
    int h = (int)((double)p.h*w/(2*p.w));
    if (h > 12) { h=12; w=(int)(24.0*p.w/p.h); }
    if (!h) h=1;
    if (!w) w=1;
    if (ui_picture(p.rgb,p.w,p.h,w,h)) {
        free(p.rgb);
        return true;
    }
    // 不支持图形协议时，改用色块或字符显示
    for (int y=0; y<h; ++y) {
        for (int x=0; x<w; ++x) {
            // 把缩略图坐标换算成原图坐标，每个像素占三个字节
            unsigned char *c = p.rgb + 3*((y*p.h/h)*p.w + x*p.w/w);
            if (color) ui_pixel(c[0],c[1],c[2]);
            else ui_char(" .:-=+*#%@"[(3*c[0]+6*c[1]+c[2])/256]);
        }
        ui_line("");
    }
    free(p.rgb);
    return true;
}

/* 用系统看图程序打开配图 */
bool open_image(int id)
{
    char path[64];
    filename(path,id);
#ifdef _WIN32
    return (INT_PTR)ShellExecuteA(NULL,"open",path,NULL,NULL,SW_SHOW) > 32;
#else
#ifdef __APPLE__
    char *program="/usr/bin/open";
#else
    char *program="/usr/bin/xdg-open";
#endif
    char *args[]={program,path,NULL};
    pid_t pid;
    int status;
    return !posix_spawn(&pid,program,NULL,NULL,args,environ) &&
           waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status);
#endif
}
