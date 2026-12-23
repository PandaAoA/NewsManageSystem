#include "lab.h"

/* 按新闻编号统计评论，和显示在第几行无关 */
static int comments_for(const App *app, int id)
{
    int count = 0;
    for (const Comment *p = app->comments; p; p = p->next)
        if (p->news_id == id && !p->hidden) ++count;
    return count;
}

/* 评论、修改每页条数、归档并恢复 */
bool lab5(App *app, bool alt)
{
    int id = 15;
    if (!login(app, "user01", "CampusDemo1")) return false;
    if (!add_comment(app, id, "请问周末也开放吗？")) return false;
    printf("评论 %d 条\n", comments_for(app, id));

    if (!login(app, "admin", "CampusDemo1")) return false;
    Settings s = app->settings;
    s.page_size = alt ? 5 : 4;
    if (!set_settings(app, s)) return false;
    if (!archive_news(app, id)) return false;
    printf("在用 %d，归档 %d\n", news_find(&app->news, id) != NULL,
           news_find(&app->archive, id) != NULL);
    if (!restore_news(app, id)) return false;
    printf("恢复后评论 %d 条，每页 %d 条\n",
           comments_for(app, id), app->settings.page_size);
    return comments_for(app, id) == 4 && app->settings.page_size == s.page_size;
}
