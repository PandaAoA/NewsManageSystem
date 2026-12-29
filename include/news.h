#ifndef CAMPUS_NEWS_H
#define CAMPUS_NEWS_H
#include "model.h"
#include <stdbool.h>

const char *category_name(Category category);
const char *status_name(ReviewStatus status);
bool valid_date(const char *s, bool with_time);
bool news_valid(const News *item);
/* 查询只借用节点，调用者不可释放它。摘除、重载或清空后需重新查询。 */
const News *news_find(const NewsList *list, int id);
News *news_find_mut(NewsList *list, int id);
int news_next_id(const NewsList *list); /* 编号耗尽时返回 0 */
/* 尾插创建独立副本。重复 ID、字段不合法或分配失败时保持原表不变。 */
bool news_append(NewsList *list, const News *item);
/* 摘除并释放内存节点*/
bool news_remove(NewsList *list, int id);
void news_clear(NewsList *list);
#endif
