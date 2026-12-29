#include "news.h"
#include <limits.h>
#include <stdlib.h>

// 根据分类编号返回名称
const char *category_name(Category category)
{
    switch (category) {
        case NOTICE: return "通知";
        case ANNOUNCEMENT: return "公告";
        case BRIEF: return "简讯";
        default: return NULL;
    }
}

// 取得审核状态的中文名称
const char *status_name(ReviewStatus status)
{
    return status == PUBLISHED ? "已发布" : status == PENDING ? "待审核" : "已驳回";
}

// 检查日期和时间是否合法
bool valid_date(const char *s, bool with_time)
{
    const char *shape = with_time ? "0000-00-00 00:00:00" : "0000-00-00";
    size_t i = 0;
    for (; shape[i]; ++i) {
        if (shape[i] == '0' ? (s[i] < '0' || s[i] > '9') : s[i] != shape[i])
            return false;
    }
    if (s[i]) return false;
    int year = atoi(s), month = atoi(s + 5), day = atoi(s + 8);
    static const int days[] = {0,31,28,31,30,31,30,31,31,30,31,30,31};
    if (!year || month < 1 || month > 12) return false;
    bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    if (day < 1 || day > days[month] + (month == 2 && leap)) return false;
    return !with_time || (atoi(s + 11) < 24 && atoi(s + 14) < 60 && atoi(s + 17) < 60);
}

// 检查文字长度和可用字符
static bool valid_text(const char *s, size_t capacity, bool multiline, bool optional)
{
    bool visible = false;
    for (size_t i = 0; i < capacity; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (!c) return optional || visible;
        if (multiline && (c == '\n' || c == '\t')) continue;
        if (c < 32 || c == 127) return false;
        if (c != ' ') visible = true;
    }
    return false; // 数组内未找到结束符
}

// 检查新闻各字段是否符合要求
bool news_valid(const News *n)
{
    return n->id > 0 && n->author_id > 0 && category_name(n->category)
        && valid_text(n->title, sizeof n->title, false, false)
        && valid_text(n->content, sizeof n->content, true, false)
        && valid_text(n->reason, sizeof n->reason, true, true)
        && valid_date(n->submitted, true)
        && (n->status == PUBLISHED ? valid_date(n->published, false)
            : (n->status == PENDING || n->status == REJECTED) && !n->published[0]);
}

// 按编号查找新闻
static News *find_node(News *node, int id)
{
    while (node && node->id != id) node = node->next;
    return node;
}

const News *news_find(const NewsList *list, int id)
{
    return find_node(list->head, id);
}

News *news_find_mut(NewsList *list, int id)
{
    return find_node(list->head, id);
}

// 取得下一个可用编号
int news_next_id(const NewsList *list)
{
    int max_id = 0;
    for (const News *p = list->head; p; p = p->next)
        if (p->id > max_id) max_id = p->id;
    return max_id == INT_MAX ? 0 : max_id + 1;
}

// 把新闻复制到链表末尾
bool news_append(NewsList *list, const News *item)
{
    if (!news_valid(item) || news_find(list, item->id)) return false;
    News *node = malloc(sizeof *node);
    if (!node) return false;
    // 复制内容后断开原来的 next，避免连入其他节点
    *node = *item;
    node->next = NULL; // 新节点放在表尾
    if (list->tail) list->tail->next = node;
    else list->head = node; // 空表先设置头指针
    list->tail = node;
    ++list->count;
    return true;
}

// 按编号删除节点
bool news_remove(NewsList *list, int id)
{
    News *prev = NULL;
    News *cur = list->head;
    while (cur && cur->id != id) {
        prev = cur;
        cur = cur->next;
    }
    if (!cur) return false;
    // 如果删掉的是最后一个节点，尾指针也要改
    if (prev) prev->next = cur->next;
    else list->head = cur->next;
    if (list->tail == cur) list->tail = prev;
    free(cur);
    --list->count;
    return true;
}

// 释放节点并清空链表
void news_clear(NewsList *list)
{
    while (list->head) {
        News *old = list->head;
        list->head = old->next; // 先记住下一个节点
        free(old);
    }
    *list = (NewsList){0};
}
