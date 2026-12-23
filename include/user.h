#ifndef CAMPUS_USER_H
#define CAMPUS_USER_H
#include "news.h"

typedef struct User {
    int id;
    char name[32];
    bool admin, can_submit;
    unsigned char salt[16], verifier[32];
    struct User *next;
} User;

typedef struct Comment {
    int id, news_id, author_id;
    char created[20], text[512];
    bool hidden;
    struct Comment *next;
} Comment;

typedef struct {
    int page_size;
    bool by_author, descending;
} Settings;

typedef struct {
    int order[3];        /* 保持分类编号固定，只改变录入菜单的顺序 */
    bool disabled[4];    /* 下标 1 至 3 分别对应三种分类 */
} Categories;

/* current 只是对用户链表节点的借用，NULL 代表访客，退出登录无需释放节点。 */
typedef struct {
    NewsList news, archive;
    Comment *comments;
    struct Extra *extras;
    Settings settings;
    Categories categories;
    bool recovery_needed; /* 已写归档但在用文件未替换，停止交互等待重启 */
    User *users;
    const User *current;
} App;

const char *account_name(const App *app, int id);
bool update_account(App *app, int id, const char *name, const char *password);
bool users_load(App *app);
void users_clear(App *app);
bool login(App *app, const char *name, const char *password);
bool create_account(App *app, const char *name, const char *password);
bool set_permission(App *app, int id, bool allow);
bool is_admin(const App *app);
bool can_submit(const App *app);
#endif
