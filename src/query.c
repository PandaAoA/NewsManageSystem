#include "query.h"
#include "workflow.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

// 把年或月补成起始日或结束日
static bool expand(const char *s, size_t len, bool end, char date[11])
{
    if (len != 4 && len != 7 && len != 10) return false;
    strcpy(date, end ? "0000-12-31" : "0000-01-01");
    memcpy(date, s, len);
    if (end && len == 7) {
        for (int d = 31; d >= 28; --d) {
            snprintf(date + 8, 3, "%02d", d);
            if (valid_date(date, false)) return true;
        }
        return false;
    }
    return valid_date(date, false);
}

// 解析查询日期和时间段
bool parse_range(const char *input, DateRange *out)
{
    DateRange r = {0};
    if (*input) {
        const char *sep = strchr(input, '~');
        const char *right = sep ? sep + 1 : input;
        size_t len = sep ? (size_t)(sep - input) : strlen(input);
        if (!expand(input, len, false, r.start) || !expand(right, strlen(right), true, r.end)
            || strcmp(r.start, r.end) > 0) return false;
    }
    *out = r;
    return true;
}

// 判断发布日期是否在区间内
static bool in_range(const News *n, DateRange r)
{
    return !r.start[0] || (n->status == PUBLISHED && strcmp(n->published, r.start) >= 0
                           && strcmp(n->published, r.end) <= 0);
}

// 菜单控制入口，查询仍需独立检查权限
static bool in_view(const App *app, const News *n, View view)
{
    if (!visible(app, n)) return false;
    switch (view) {
        case PUBLIC_FEED: return n->status == PUBLISHED;
        case MY_POSTS: return app->current && n->author_id == app->current->id;
        case QUEUE: return is_admin(app) && n->status == PENDING;
        case ALL_POSTS:
        case ARCHIVE: return is_admin(app);
    }
    return false;
}

// 组合查询要求所有非空条件同时满足
static bool matches(const News *n, const NewsFilter *f)
{
    return (!f->category || (int)n->category == f->category)
        && strstr(n->title, f->title) && strstr(n->content, f->content)
        && in_range(n, f->dates);
}

// 主键可升降序，同值始终按编号升序
static int compare_rows(const Row *a, const Row *b, bool descending)
{
    int cmp = descending ? strcmp(b->key, a->key) : strcmp(a->key, b->key);
    if (cmp) return cmp;
    return a->item->id - b->item->id;  // 编号都是正整数
}

static int ascending(const void *a, const void *b) { return compare_rows(a, b, false); }
static int descending(const void *a, const void *b) { return compare_rows(a, b, true); }

// 遍历原链表一次，为每条命中记录计算一次排序键
bool query_news(const App *app, View view, const NewsFilter *filter, Settings order, QueryResult *out)
{
    *out = (QueryResult){0};
    // 访客只允许查看默认列表
    if (!app->current && (view != PUBLIC_FEED || filter->title[0] || filter->content[0]
        || filter->category || filter->dates.start[0] || order.by_author != app->settings.by_author
        || order.descending != app->settings.descending)) return false;
    if ((view == ARCHIVE || view == QUEUE || view == ALL_POSTS) && !is_admin(app)) return false;
    const NewsList *list = view == ARCHIVE ? &app->archive : &app->news;
    if (!list->count) return true;
    out->rows = calloc(list->count, sizeof(Row));
    if (!out->rows) return false;
    for (const News *p = list->head; p; p = p->next) {
        if (!in_view(app, p, view) || !matches(p, filter)) continue;
        Row *row = &out->rows[out->count++];
        row->item = p;
        if (order.by_author) strcpy(row->key, account_name(app, p->author_id));
        else snprintf(row->key, sizeof row->key, "%.10s", *p->published ? p->published : p->submitted);
    }
    qsort(out->rows, out->count, sizeof(Row), order.descending ? descending : ascending);
    return true;
}

// 判断新闻是否计入发稿量
static bool countable(const App *app, const News *p, DateRange dates)
{
    return p->status == PUBLISHED && in_range(p, dates)
        && (is_admin(app) || (app->current && p->author_id == app->current->id));
}

// 按作者统计在用和归档的发稿量
bool publication_counts(const App *app, DateRange dates, AuthorCount **out, size_t *count)
{
    *out = NULL;
    *count = 0;
    if (!app->current) return false;
    bool admin = is_admin(app);
    // 先给每个用户留一行，没有发稿也显示 0
    size_t capacity = 1;
    if (admin) {
        for (const User *u = app->users; u; u = u->next) ++capacity;
        capacity += app->news.count + app->archive.count;
    }
    AuthorCount *rows = calloc(capacity, sizeof *rows);
    if (!rows) return false;
    if (admin) {
        for (const User *u = app->users; u; u = u->next)
            rows[(*count)++].author_id = u->id;
    } else rows[(*count)++].author_id = app->current->id;
    // 已发布后又删除的新闻也要统计
    const News *heads[] = {app->news.head, app->archive.head};
    for (int i = 0; i < 2; ++i) {
        for (const News *p = heads[i]; p; p = p->next) {
            if (!countable(app, p, dates)) continue;
            size_t k = 0;
            while (k < *count && rows[k].author_id != p->author_id) ++k;
            if (k == *count) rows[(*count)++].author_id = p->author_id;
            if (i) ++rows[k].archived;
            else ++rows[k].active;
        }
    }
    *out = rows;
    return true;
}

// 统计指定年份各月的发稿量
bool monthly_counts(const App *app, const char *year, size_t months[12])
{
    DateRange range;
    memset(months, 0, 12 * sizeof *months);
    if (!app->current || strlen(year) != 4 || !parse_range(year, &range)) return false;
    // 已发布后又删除的新闻也要统计
    const News *heads[] = {app->news.head, app->archive.head};
    for (int i = 0; i < 2; ++i) {
        for (const News *p = heads[i]; p; p = p->next) {
            if (!countable(app, p, range)) continue;
            // 跳过年份和横线，1 月存入下标 0
            int month = atoi(p->published + 5);
            ++months[month - 1];
        }
    }
    return true;
}
