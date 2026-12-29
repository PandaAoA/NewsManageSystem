#ifdef _WIN32
#define NOMINMAX
#endif
#include "ui.hpp"
#include <ftxui/dom/node.hpp>
#include <openssl/evp.h>
#include <iostream>
#include <fstream>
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

namespace campus {
using namespace ftxui;
namespace {
struct Picture {
    int w = 0, h = 0;
    vector<unsigned char> rgb;

    bool allocate(unsigned width, unsigned height) {
        if (!width || !height || width > 16000000u / height) return false;
        w = int(width);
        h = int(height);
        rgb.resize(width * height * 3);
        return true;
    }
};

static bool load(const char* path, Picture& p) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    auto length = in.tellg();
    if (length <= 8 || length > 16777216) return false;
    vector<unsigned char> bytes(static_cast<size_t>(length));
    if (!in.seekg(0).read(reinterpret_cast<char*>(bytes.data()), length)) return false;

    if (!png_sig_cmp(bytes.data(), 0, 8)) {
        png_image img{};
        img.version = PNG_IMAGE_VERSION;
        png_color bg = {255, 255, 255};
        bool ok = png_image_begin_read_from_memory(&img, bytes.data(), bytes.size())
                  && p.allocate(img.width, img.height);
        img.format = PNG_FORMAT_RGB;
        if (ok) ok = png_image_finish_read(&img, &bg, p.rgb.data(), 0, nullptr);
        png_image_free(&img);
        return ok;
    }
    if (bytes[0] != 255 || bytes[1] != 216) return false;
    tjhandle decoder = tjInitDecompress();
    if (!decoder) return false;
    int w, h, sub, space;
    bool ok = !tjDecompressHeader3(decoder, bytes.data(), bytes.size(), &w, &h, &sub, &space)
              && p.allocate(w, h)
              && !tjDecompress2(decoder, bytes.data(), bytes.size(), p.rgb.data(), w, 0, h, TJPF_RGB, 0);
    tjDestroy(decoder);
    return ok;
}

static bool write_picture(FILE* out, const void* data) {
    const auto& p = *static_cast<const Picture*>(data);
    png_image img{};
    img.version = PNG_IMAGE_VERSION;
    img.format = PNG_FORMAT_RGB;
    img.width = p.w;
    img.height = p.h;
    bool ok = png_image_write_to_stdio(&img, out, 0, p.rgb.data(), 0, nullptr);
    png_image_free(&img);
    return ok;
}

static bool can_attach_image(const App* app, const News* n) {
    return n && !n->deleted_by && (is_admin(app) ||
        (can_submit(app) && n->author_id == app->current->id && n->status != PUBLISHED));
}

static string filename(int id) { return "images/" + to_string(id) + ".png"; }

static bool attach_image(const App* app, int id, const string& source) {
    if (!can_attach_image(app, news_find(&app->news, id))) return false;
    string path = filename(id);
    if (source == "-") return std::remove(path.c_str()) == 0;
    Picture p;
    if (!load(source.c_str(), p)) return false;
#ifdef _WIN32
    _mkdir("images");
#else
    mkdir("images", 0700);
#endif
    return save_file(path.c_str(), write_picture, &p);
}

static bool open_image(int id) {
    auto file = filename(id);
    char* path = file.data();
#ifdef _WIN32
    return (INT_PTR)ShellExecuteA(NULL,"open",path,NULL,NULL,SW_SHOW) > 32;
#else
#ifdef __APPLE__
    const char* program = "/usr/bin/open";
#else
    const char* program = "/usr/bin/xdg-open";
#endif
    char *args[]={const_cast<char*>(program),path,nullptr};
    pid_t pid;
    int status;
    return !posix_spawn(&pid,program,nullptr,nullptr,args,environ) &&
           waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status);
#endif
}

// 配图是正文中的一个 FTXUI 节点。FTXUI 决定布局与裁剪，帧输出后再发送可见像素。
class ArticleImage final : public Node {
    Picture pixels{};
    Box area{0, -1, 0, -1}, previous{};
    int previous_top = 0;
    bool shown = false;

    void hide() {
        if (shown) std::cout << "\033_Ga=d,d=I,i=73149,q=2;\033\\" << std::flush;
        shown = false;
    }

public:
    explicit ArticleImage(Picture p) : pixels(std::move(p)) {}
    ~ArticleImage() override { hide(); }

    void ComputeRequirement() override {
        requirement_.min_x = std::clamp(24 * pixels.w / pixels.h, 1, 60);
        requirement_.min_y = std::clamp(30 * pixels.h / pixels.w, 1, 12);
    }

    void Render(Screen& screen) override {
        area = Box::Intersection(box_, screen.stencil);
    }

    void paint() {
        if (shown && area == previous && previous_top == box_.y_min) return;
        hide();
        if (area.IsEmpty()) return;
        previous = area;
        previous_top = box_.y_min;
        shown = true;
        int cols = area.x_max - area.x_min + 1, rows = area.y_max - area.y_min + 1;
        int w = std::min(pixels.w, cols * 16), h = std::min(pixels.h, rows * 32);
        int height = box_.y_max - box_.y_min + 1;
        std::cout << "\0337\033[" << area.y_min+1 << ";" << area.x_min+1 << "H"
                  << "\033_Ga=T,f=24,i=73149,q=2,C=1,s=" << w << ",v=" << h
                  << ",c=" << cols << ",r=" << rows << ",";
        // 3072 字节 RGB 编码后正好是 Kitty 每块允许的 4096 个 Base64 字符。
        unsigned char block[3072], encoded[4097];
        int used = 0;
        for (int y = 0; y < h; ++y) {
            int sy = int((area.y_min - box_.y_min + double(y) * rows / h) * pixels.h / height);
            for (int x = 0; x < w; ++x) {
                int sx = int(double(x) * pixels.w / w);
                std::memcpy(block + used, pixels.rgb.data() + 3 * (sy * pixels.w + sx), 3);
                used += 3;
                bool last = y == h-1 && x == w-1;
                if (used < 3072 && !last) continue;
                EVP_EncodeBlock(encoded, block, used);
                std::cout << "m=" << !last << ";" << encoded << "\033\\";
                if (!last) std::cout << "\033_G";
                used = 0;
            }
        }
        std::cout << "\0338" << std::flush;
    }
};

} // namespace

Action UI::article_image(const News& news, Elements& rows, vector<Command>& actions) {
    int id = news.id;
    Picture pixels;
    Action paint;
    if (load(filename(id).c_str(), pixels)) {
        auto image = std::make_shared<ArticleImage>(std::move(pixels));
        rows.push_back(image | hcenter);
        paint = [image] { image->paint(); };
        actions.push_back({'i', "系统查看器打开配图", [=] {
            home(open_image(id) ? "已请求打开图片。" : "无法打开图片。");
        }});
    }
    if (can_attach_image(&app, &news)) actions.push_back({'j', "设置配图", [=] {
        form("设置配图", {{"PNG / JPEG 路径", "不加引号，输入 - 移除"}}, [=](const Values& v) {
            if (attach_image(&app, id, v[0])) home("配图已更新。");
            else error = "配图失败，请检查路径、格式和大小。";
        });
    }});
    return paint;
}
} // namespace campus
