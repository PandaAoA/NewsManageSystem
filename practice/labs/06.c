#include "lab.h"

/* 比较查询命中数和历史发布量 */
bool lab6(App *app, bool alt)
{
    if (!login(app, "admin", "CampusDemo1")) return false;
    NewsFilter f = {.title="讲座", .category=NOTICE};
    if (!parse_range("2025-03", &f.dates)) return false;
    Settings order = app->settings;
    order.by_author = false;
    order.descending = alt;

    Row *rows = NULL;
    if (!query_news(app, PUBLIC_FEED, &f, order, &rows)) return false;
    int count = 0;
    for (const Row *r = rows; r; r = r->next) {
        if (count < 2) printf("%s #%d\n", r->item->published, r->item->id);
        ++count;
    }
    category_chart(rows);
    free_rows(rows);
    printf("符合条件 %d 条\n", count);

    size_t months[12];
    if (!monthly_counts(app, "2025", months)) return false;
    printf("3 月累计发布 %zu 条\n", months[2]);
    return count == 18 && months[2] == 30;
}
