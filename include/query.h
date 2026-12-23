#ifndef CAMPUS_QUERY_H
#define CAMPUS_QUERY_H
#include "user.h"

/* 空区间表示不限日期。非空时两个端点均为完整日期，且包含端点。 */
typedef struct { char start[11], end[11]; } DateRange;
typedef enum { PUBLIC_FEED, MY_POSTS, QUEUE, ALL_POSTS, ARCHIVE, FAVORITES, HOT } View;

typedef struct {
    char title[256], content[512];
    int category; /* 0 表示所有分类 */
    DateRange dates;
} NewsFilter;

/* 结果链表只借用原节点。释放结果时不释放新闻，也不改变原表顺序。 */
typedef struct Row {
    const News *item;
    struct Row *next;
} Row;

typedef struct {
    int author_id;
    size_t active, archived;
} AuthorCount;

bool parse_range(const char *input, DateRange *out);
bool query_news(const App *app, View view, const NewsFilter *filter, Settings order, Row **out);
void free_rows(Row *head);
/* 成功后由调用者 free(*out)，普通用户只能得到本人一行。 */
bool publication_counts(const App *app, DateRange dates, AuthorCount **out, size_t *count);
bool monthly_counts(const App *app, const char *year, size_t months[12]);
#endif
