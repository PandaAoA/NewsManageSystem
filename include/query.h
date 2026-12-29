#ifndef CAMPUS_QUERY_H
#define CAMPUS_QUERY_H
#include "user.h"

/* 空区间表示不限日期。非空时两个端点均为完整日期，且包含端点。 */
typedef struct { char start[11], end[11]; } DateRange;
typedef enum { PUBLIC_FEED, MY_POSTS, QUEUE, ALL_POSTS, ARCHIVE } View;

typedef struct {
    char title[TITLE_CAP], content[512];
    int category; /* 0 表示所有分类 */
    DateRange dates;
} NewsFilter;

/* 查询结果只借用新闻节点，排序时只移动引用和排序键。 */
typedef struct {
    const News *item;
    char key[USER_NAME_CAP];  /* 账号名或 YYYY-MM-DD */
} Row;

typedef struct {
    Row *rows;  /* 使用完毕后 free(result.rows) */
    size_t count;
} QueryResult;

typedef struct {
    int author_id;
    size_t active, archived;
} AuthorCount;

bool parse_range(const char *input, DateRange *out);
bool query_news(const App *app, View view, const NewsFilter *filter, Settings order, QueryResult *out);
/* 成功后由调用者 free(*out)，普通用户只能得到本人一行。 */
bool publication_counts(const App *app, DateRange dates, AuthorCount **out, size_t *count);
bool monthly_counts(const App *app, const char *year, size_t months[12]);
#endif
