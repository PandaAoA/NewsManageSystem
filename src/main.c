#include "terminal.h"
#include "extra.h"
#include "console.h"
#include "storage.h"
#include "settings.h"
#include "comment.h"
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#endif

/* 加载数据，进入主菜单，退出时释放内存 */
int main(void)
{
#ifdef _WIN32
    /* 退出前还原控制台编码 */
    UINT input_cp = GetConsoleCP(), output_cp = GetConsoleOutputCP();
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);
#endif
    App app = {0};
    // 两张新闻表都读完后才能核对重复编号
    bool loaded = news_load(&app.news, "news.txt") && archive_load(&app.archive)
        && users_load(&app) && settings_load(&app) && comments_load(&app) && extras_load(&app) && reconcile(&app);
    if (loaded) loaded = ui_start();
    if (loaded) {
        console_run(&app);
        ui_stop();
    }
    else fprintf(stderr, "数据或配置加载失败，已停止启动以保护原文件。\n");
    extras_clear(&app);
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
