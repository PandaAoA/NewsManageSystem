#include "extra.h"
#include "query.h"
#include "workflow.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* 把年或月补成起始日或结束日 */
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

/* 解析查询日期和时间段 */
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

/* 判断发布日期是否在区间内 */
static bool in_range(const News *n, DateRange r)
{
    return !r.start[0] || (n->status == PUBLISHED && strcmp(n->published, r.start) >= 0
                           && strcmp(n->published, r.end) <= 0);
}

/* 判断新闻是否符合当前列表和筛选条件 */
static bool matches(const App *app, const News *n, View view, const NewsFilter *f)
{
    if (!visible(app, n)) return false;
    // 先检查列表范围，再比较标题、分类和日期
    switch (view) {
        case FAVORITES: if (!starred(app, n->id) || n->status != PUBLISHED) return false; break;
        case HOT:
        case PUBLIC_FEED: if (n->status != PUBLISHED) return false; break;
        case MY_POSTS: if (!app->current || n->author_id != app->current->id) return false; break;
        case QUEUE: if (!is_admin(app) || n->status != PENDING) return false; break;
        case ALL_POSTS:
        case ARCHIVE: if (!is_admin(app)) return false; break;
        default: return false;
    }
    return (!f->category || (int)n->category == f->category)
        && strstr(n->title, f->title) && strstr(n->content, f->content)
        && in_range(n, f->dates);
}

/* 比较两篇新闻的显示顺序 */
static bool before(const App *app, View view, Settings order, const News *a, const News *b)
{
    if (view == HOT) {
        size_t x = score(app, a->id), y = score(app, b->id);
        if (x != y) return x > y;
    }
    if (view == PUBLIC_FEED && pinned(app, a->id) != pinned(app, b->id))
        return pinned(app, a->id);
    int cmp = order.by_author
        ? strcmp(account_name(app, a->author_id), account_name(app, b->author_id))
        : strncmp(a->published[0] ? a->published : a->submitted,
                  b->published[0] ? b->published : b->submitted, 10);
    if (!cmp) return a->id < b->id;
    return order.descending ? cmp > 0 : cmp < 0;
}

/* 用归并排序调整查询结果的顺序 */
static Row *sort_rows(const App *app, View view, Settings order, Row *left)
{
    if (!left || !left->next) return left;
    // 快指针走到末尾时，慢指针正好停在前半段的末尾
    Row *slow = left, *fast = left->next;
    while (fast && fast->next) {
        slow = slow->next;
        fast = fast->next->next;
    }
    Row *right = slow->next;
    slow->next = NULL;
    left = sort_rows(app, view, order, left);
    right = sort_rows(app, view, order, right);
    // 每次取两段中排在前面的节点接到结果末尾
    Row dummy = {0}, *tail = &dummy;
    while (left && right) {
        Row **pick = before(app, view, order, left->item, right->item) ? &left : &right;
        tail->next = *pick;
        *pick = (*pick)->next;
        tail = tail->next;
    }
    tail->next = left ? left : right;
    return dummy.next;
}

/* 释放查询结果，保留原新闻 */
void free_rows(Row *head)
{
    while (head) {
        Row *next = head->next;
        free(head);
        head = next;
    }
}

/* 筛选新闻并返回排序后的结果链表 */
bool query_news(const App *app, View view, const NewsFilter *filter, Settings order, Row **out)
{
    *out = NULL;
    /* 访客只允许查看默认列表 */
    if (!app->current && (view != PUBLIC_FEED || filter->title[0] || filter->content[0]
        || filter->category || filter->dates.start[0] || order.by_author != app->settings.by_author
        || order.descending != app->settings.descending)) return false;
    if ((view == ARCHIVE || view == QUEUE || view == ALL_POSTS) && !is_admin(app)) return false;
    const NewsList *list = view == ARCHIVE ? &app->archive : &app->news;
    Row *head = NULL;
    for (const News *p = list->head; p; p = p->next) {
        if (!matches(app, p, view, filter)) continue;
        Row *row = malloc(sizeof *row);
        if (!row) { free_rows(head); return false; }
        // 只记录地址，不复制正文
        *row = (Row){p, head};
        head = row;
    }
    *out = sort_rows(app, view, order, head);
    return true;
}

/* 判断新闻是否计入发稿量 */
static bool countable(const App *app, const News *p, DateRange dates)
{
    return p->status == PUBLISHED && in_range(p, dates)
        && (is_admin(app) || (app->current && p->author_id == app->current->id));
}

/* 按作者统计在用和归档的发稿量 */
bool publication_counts(const App *app, DateRange dates, AuthorCount **out, size_t *count)
{
    *out = NULL;
    *count = 0;
    if (!app->current) return false;
    bool admin = is_admin(app);
    /* 先给每个用户留一行，没有发稿也显示 0 */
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

/* 统计指定年份各月的发稿量 */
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
