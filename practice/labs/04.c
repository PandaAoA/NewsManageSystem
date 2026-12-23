#include "lab.h"

bool lab4(App *app, bool alt)
{
    News draft = {.category=NOTICE, .title="摄影交流会", .content="周五下午三点"};
    printf("访客可投稿 %d\n", can_submit(app));
    CHECK(login(app, "user01", "CampusDemo1") && submit(app, 0, &draft));
    const News *n = app->news.tail;
    printf("#%d 作者可见 %d，作者能自审 %d\n", n->id, visible(app, n), review(app, n->id, true, ""));
    app->current = NULL;
    printf("审核前访客可见 %d\n", visible(app, n));
    CHECK(login(app, "admin", "CampusDemo1"));
    CHECK(review(app, n->id, !alt, alt ? "请补地点" : ""));
    app->current = NULL;
    printf("状态 %d，发布日期 [%s]，理由 [%s]，访客可见 %d\n",
           n->status, n->published, n->reason, visible(app, n));
    CHECK(login(app, "user01", "CampusDemo1"));
    printf("作者未读消息 %d\n", unread(app));
    CHECK(mark_read(app));
    printf("标记后未读 %d\n", unread(app));
    return n->status == (alt ? REJECTED : PUBLISHED) && !unread(app);
}
