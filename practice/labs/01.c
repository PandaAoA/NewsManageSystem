#include "lab.h"

static void show(const NewsList *list)
{
    printf("头 #%d，尾 #%d，共 %zu 条（0 表示空）\n",
           list->head ? list->head->id : 0, list->tail ? list->tail->id : 0, list->count);
}

bool lab1(App *app, bool alt)
{
    CHECK(app->news.head && app->news.head->next);
    News a = *app->news.head, b = *a.next;
    NewsList list = {0};
    show(&list);
    CHECK(news_append(&list, &a));
    show(&list);
    if (alt) b.id = a.id;
    bool added = news_append(&list, &b);
    printf("第二次尾插成功 %d\n", added);
    show(&list);
    a.title[0] = 0;
    printf("清空局部标题后，节点标题仍为《%s》\n", list.head->title);
    news_remove(&list, b.id);
    show(&list);
    bool ok = added == !alt && list.count == (alt ? 0u : 1u);
    news_clear(&list);
    return ok;
}
