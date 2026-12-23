#include "lab.h"

bool lab3(App *app, bool alt)
{
    CHECK(login(app, "user01", "CampusDemo1") && can_submit(app));
    News draft = {.category=NOTICE, .title="借书提醒", .content="周五前归还"};
    if (alt) {
        // 让正式版无法独占创建临时文件。
        FILE *out = fopen("news.txt.tmp", "wx");
        CHECK(out);
        fclose(out);
    }
    size_t before = app->news.count;
    bool saved = submit(app, 0, &draft);
    printf("投稿成功 %d，原有 %zu 条，内存 %zu 条", saved, before, app->news.count);
    size_t after = app->news.count;
    CHECK(news_load(&app->news, "news.txt"));
    printf("，重读文件 %zu 条\n", app->news.count);
    return saved == !alt && after == before + saved && after == app->news.count;
}
