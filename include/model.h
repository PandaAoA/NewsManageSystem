#ifndef CAMPUS_MODEL_H
#define CAMPUS_MODEL_H
#include <stddef.h>

/* 新闻分类 */
typedef enum { NOTICE = 1, ANNOUNCEMENT, BRIEF } Category;
typedef enum { PENDING = 0, PUBLISHED, REJECTED } ReviewStatus;

/* 新闻节点 */
typedef struct News {
    int id;
    char title[256];
    char content[8192];
    int author_id;          /* 登录功能完成后关联用户，改名不会影响历史记录 */
    Category category;
    char submitted[20];     /* 本地时间 YYYY-MM-DD HH:MM:SS */
    char published[11];     /* YYYY-MM-DD */
    ReviewStatus status;
    char reason[256];       /* 审核驳回原因 */
    char deleted[20];       /* 归档记录处：删除时间和操作者 */
    int deleted_by;
    struct News *next;
} News;

/* 新闻列表 */
typedef struct {
    News *head;
    News *tail;
    size_t count;
} NewsList;
#endif
