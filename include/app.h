#ifndef CAMPUS_APP_H
#define CAMPUS_APP_H
#include "model.h"

enum { MAX_PAGE_SIZE = 50 };

typedef struct {
    int page_size;
    bool by_author, descending;
} Settings;

typedef struct {
    int order[CATEGORY_COUNT];        /* 保持分类编号固定，只改变录入菜单的顺序 */
    bool disabled[CATEGORY_COUNT + 1];    /* 下标为分类编号，0 不使用 */
} Categories;

/* current 只是对用户链表节点的借用，NULL 代表访客，退出登录无需释放节点。 */
typedef struct {
    NewsList news, archive;
    Comment *comments;
    Settings settings;
    Categories categories;
    bool recovery_needed; /* 两张表只写入了一张，停止交互等待重启 */
    User *users;
    const User *current;
} App;

#endif
