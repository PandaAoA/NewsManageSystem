#include "ui/ui.hpp"
#include <ftxui/component/loop.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <iostream>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

static void run(App& app) {
    using namespace ftxui;
    campus::UI ui(app);
    if (app.users) ui.home();
    else ui.credentials(true);

    auto screen = ScreenInteractive::Fullscreen();
    auto root = Renderer([&] { return ui.current->Render(); }) | CatchEvent([&](Event e) {
        // 回调可能切换页面，保留当前组件直到本次按键处理完毕。
        auto page = ui.current;
        return !ui.quit && page->OnEvent(e);
    });
    Loop loop(&screen, root);
    loop.RunOnce();
    while (!ui.quit && !loop.HasQuitted()) {
        if (ui.after_draw) ui.after_draw();
        loop.RunOnceBlocking();
    }
    ui.after_draw = {};
    ui.current.reset();  // 退出全屏前清理详情中的 Kitty 图片
}

int main() {
#ifdef _WIN32
    bool interactive = _isatty(0) && _isatty(1);
#else
    bool interactive = isatty(0) && isatty(1);
#endif
    if (!interactive) {
        std::cerr << "请在交互式终端中启动校园新闻系统。\n";
        return EXIT_FAILURE;
    }
#ifdef _WIN32
    UINT input_cp = GetConsoleCP(), output_cp = GetConsoleOutputCP();
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);
#endif
    App app{};
    bool loaded = news_load(&app.news, "news.txt") && archive_load(&app.archive)
        && users_load(&app) && settings_load(&app) && comments_load(&app) && reconcile(&app);
    if (loaded) run(app);
    else std::cerr << "数据或配置加载失败，已停止启动以保护原文件。\n";
    if (app.recovery_needed) std::cerr << "文件替换中断，请重启程序完成对账。\n";
    comments_clear(&app);
    news_clear(&app.archive);
    users_clear(&app);
    news_clear(&app.news);
#ifdef _WIN32
    if (input_cp) SetConsoleCP(input_cp);
    if (output_cp) SetConsoleOutputCP(output_cp);
#endif
    return loaded && !app.recovery_needed ? EXIT_SUCCESS : EXIT_FAILURE;
}
