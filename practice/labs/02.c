#include "lab.h"

bool lab2(App *app, bool alt)
{
    CHECK(app->news.head);
    News item = *app->news.head;
    strcpy(item.content, "第一行\n第二行\t结束");
    NewsList one = {0};
    CHECK(news_append(&one, &item));
    bool saved = news_save(&one, "one.txt");
    news_clear(&one);
    CHECK(saved);
    if (alt) {
        FILE *out = fopen("one.txt", "a");
        CHECK(out);
        fputs("缺少字段\n", out);
        CHECK(fclose(out) == 0);
    }
    size_t before = app->news.count;
    bool loaded = news_load(&app->news, "one.txt");
    printf("加载成功 %d，原表 %zu 条，现有 %zu 条\n", loaded, before, app->news.count);
    if (loaded && app->news.head) printf("正文：%s\n", app->news.head->content);
    return alt ? !loaded && app->news.count == before :
        loaded && app->news.count == 1 && !strcmp(item.content, app->news.head->content);
}
