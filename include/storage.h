#ifndef CAMPUS_STORAGE_H
#define CAMPUS_STORAGE_H
#include "news.h"
#include <stdio.h>

/* 业务模块提供写入函数，统一在临时文件完整写入后替换原件。 */
typedef bool (*FileWriter)(FILE *out, const void *data);
bool save_file(const char *path, FileWriter writer, const void *data);

bool commit_move(const NewsList *to, const NewsList *from, bool restoring, bool *recovery);
/* 传入已初始化的链表。文件不存在按首次启动处理，格式错误则保留原表。 */
bool archive_load(NewsList *list);
bool replace_file(const char *tmp, const char *path);
int number(const char *s);
bool news_load(NewsList *list, const char *path);
bool news_save(const NewsList *list, const char *path);
#endif
