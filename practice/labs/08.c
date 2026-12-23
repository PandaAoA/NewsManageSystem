#include "lab.h"

// 模拟已写入归档，但在用文件还没更新的瞬间。
bool lab8(App *app, bool alt)
{
    CHECK(login(app, "admin", "CampusDemo1"));
    CHECK(news_save(&app->news, "before.txt"));
    CHECK(archive_news(app, 15));
    CHECK(news_load(&app->news, "before.txt"));
    if (alt) {
        for (News *p = app->news.head; p; p = p->next)
            if (p->id == 15) strcpy(p->title, "同编号的另一篇文章");
    }
    CHECK(news_save(&app->news, "news.txt"));
    printf("核对前 #15 同时存在于两张表\n");
    bool ok = reconcile(app);
    bool active = news_find(&app->news, 15) != NULL;
    bool archived = news_find(&app->archive, 15) != NULL;
    printf("允许继续启动 %d，在用 %d，归档 %d\n", ok, active, archived);
    return ok == !alt && active == alt && archived;
}
