#ifndef CAMPUS_MODEL_H
#define CAMPUS_MODEL_H
#include <stddef.h>
#include <stdbool.h>

// 新闻分类
typedef enum { NOTICE = 1, ANNOUNCEMENT, BRIEF, CATEGORY_END } Category;
enum { CATEGORY_COUNT = CATEGORY_END - 1, USER_NAME_CAP = 32, TITLE_CAP = 256, CONTENT_CAP = 8192 };
typedef enum { PENDING = 0, PUBLISHED, REJECTED } ReviewStatus;

// 新闻节点
typedef struct News {
    int id;
    char title[TITLE_CAP];
    char content[CONTENT_CAP];
    int author_id;          /* 用户唯一编号，改名不会影响历史记录 */
    Category category;
    char submitted[20];     /* 本地时间 YYYY-MM-DD HH:MM:SS */
    char published[11];     /* YYYY-MM-DD */
    ReviewStatus status;
    char reason[256];       /* 审核驳回原因 */
    char deleted[20];       /* 归档记录处：删除时间和操作者 */
    int deleted_by;
    struct News *next;
} News;

// 新闻列表
typedef struct {
    News *head;
    News *tail;
    size_t count;
} NewsList;

// 用户节点
typedef struct User {
    int id;
    char name[USER_NAME_CAP];
    bool admin, can_submit;
    unsigned char salt[16], verifier[32];
    struct User *next;
} User;

// 评论节点
typedef struct Comment {
    int id, news_id, author_id;
    char created[20], text[512];
    bool hidden;
    struct Comment *next;
} Comment;

#endif
