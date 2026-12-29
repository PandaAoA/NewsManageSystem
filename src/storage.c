#include "storage.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#ifdef _WIN32
#include <windows.h>
#endif

// 转义正文中的换行、制表符和反斜杠
static bool put_text(FILE *out, const char *s)
{
    for (; *s; ++s) {
        switch (*s) {
            case '\\': fputs("\\\\", out); break;
            case '\n': fputs("\\n", out); break;
            case '\t': fputs("\\t", out); break;
            default: fputc((unsigned char)*s, out);
        }
        if (ferror(out)) return false;
    }
    return true;
}

// 写入一条新闻或归档记录
static bool write_record(FILE *out, const News *n)
{
    // 归档时在原记录前加上操作人和删除时间
    if (n->deleted_by && fprintf(out, "%d\t%s\t", n->deleted_by, n->deleted) < 0)
        return false;
    return news_valid(n)
        && fprintf(out, "%d\t%d\t%d\t%s\t%s\t%d\t", n->id, n->author_id,
                   (int)n->category, n->submitted, n->published, (int)n->status) > 0
        && put_text(out, n->title) && fputc('\t', out) != EOF
        && put_text(out, n->content) && fputc('\t', out) != EOF
        && put_text(out, n->reason) && fputc('\n', out) != EOF;
}

// 遍历链表写出全部新闻
static bool write_news(FILE *out, const void *data)
{
    const NewsList *list = data;
    for (const News *p = list->head; p; p = p->next)
        if (!write_record(out, p)) return false;
    return true;
}

// 保存新闻链表
bool news_save(const NewsList *list, const char *path)
{
    return save_file(path, write_news, list);
}

// 把数据写到临时文件并返回文件名
static char *prepare_file(const char *path, FileWriter writer, const void *data)
{
    // 先写临时文件，重名时不覆盖
    size_t size = strlen(path) + sizeof ".tmp";
    char *tmp = malloc(size);
    if (!tmp) return NULL;
    snprintf(tmp, size, "%s.tmp", path);
    // 临时文件已存在时不要覆盖
    FILE *out = fopen(tmp, "wbx");
    if (!out) {
        perror(tmp);
        free(tmp);
        return NULL;
    }
    bool ok = writer(out, data);
    // 关闭文件时也可能写入失败
    if (fclose(out) != 0) ok = false;
    if (!ok) {
        remove(tmp);
        free(tmp);
        return NULL;
    }
    return tmp;
}

// 写入成功后用临时文件替换原文件
bool save_file(const char *path, FileWriter writer, const void *data)
{
    char *tmp = prepare_file(path, writer, data);
    if (!tmp) return false;
    bool ok = replace_file(tmp, path);
    if (!ok) remove(tmp);
    free(tmp);
    return ok;
}

// 两份临时文件都写好后再替换，若只替换成功一份，重启时由 reconcile 去重
bool commit_move(const NewsList *to, const NewsList *from, bool restoring, bool *recovery)
{
    const char *target = restoring ? "news.txt" : "news_del.txt";
    const char *source = restoring ? "news_del.txt" : "news.txt";
    char *a = prepare_file(target, write_news, to);
    if (!a) return false;
    char *b = prepare_file(source, write_news, from);
    bool copied = b && replace_file(a, target);
    bool ok = copied && replace_file(b, source);
    *recovery = copied && !ok;
    if (!copied) remove(a);
    if (!ok && b) remove(b);
    free(a);
    free(b);
    return ok;
}

// 把十进制字符串转为整数
int number(const char *s)
{
    if (!*s || strspn(s, "0123456789") != strlen(s)) return -1;
    errno = 0;
    long value = strtol(s, NULL, 10);
    return errno || value > INT_MAX ? -1 : (int)value;
}

// 还原文件中的转义字符
static bool decode(char *dest, size_t cap, const char *src)
{
    size_t used = 0;
    while (*src) {
        char ch = *src++;
        if (ch == '\\') {
            switch (*src++) {
                case 'n': ch = '\n'; break;
                case 't': ch = '\t'; break;
                case '\\': ch = '\\'; break;
                default: return false;
            }
        }
        if (used >= cap - 1) return false;
        dest[used++] = ch;
    }
    dest[used] = '\0';
    return true;
}

// 把一行文字拆成新闻字段
static bool parse_record(char *line, News *n)
{
    // 未审核的新闻没有发布日期，分列时保留空项
    char *fields[9] = {line};
    for (int i = 1; i < 9; ++i) {
        char *tab = strchr(fields[i - 1], '\t');
        if (!tab) return false;
        *tab = '\0';
        fields[i] = tab + 1;
    }
    if (strchr(fields[8], '\t')) return false;
    n->id = number(fields[0]);
    n->author_id = number(fields[1]);
    n->category = (Category)number(fields[2]);
    n->status = (ReviewStatus)number(fields[5]);
    return decode(n->submitted, sizeof n->submitted, fields[3])
        && decode(n->published, sizeof n->published, fields[4])
        && decode(n->title, sizeof n->title, fields[6])
        && decode(n->content, sizeof n->content, fields[7])
        && decode(n->reason, sizeof n->reason, fields[8]);
}

// 逐行读取新闻或归档记录
static bool load_records(NewsList *list, const char *path, bool archive)
{
    FILE *in = fopen(path, "rb");
    if (!in) {
        if (errno == ENOENT) {
            news_clear(list);
            return true;
        }
        perror(path);
        return false;
    }
    // 每个文本字节最多转义为两个字节，额外留出数字、分隔符和行尾空间
    char line[2 * sizeof(News) + 128];
    NewsList fresh = {0};
    size_t row = 0;
    bool ok = true;
    for (;;) {
        size_t len = 0;
        int c;
        while ((c = fgetc(in)) != EOF && c != '\n') {
            if (!c || len == sizeof line - 1) {
                ok = false;
                break;
            }
            line[len++] = (char)c;
        }
        if (ok && c == EOF && !len) break;
        ++row;
        if (len && line[len - 1] == '\r') --len;
        line[len] = '\0';
        News item = {0};
        char *record = line;
        if (archive) {
            // 先读归档多出的操作人和删除时间
            char *first = strchr(line, '\t');
            char *second = first ? strchr(first + 1, '\t') : NULL;
            if (!second) ok = false;
            else {
                *first = *second = '\0';
                item.deleted_by = number(line);
                if (item.deleted_by <= 0 || !valid_date(first + 1, true)) ok = false;
                else strcpy(item.deleted, first + 1);
                record = second + 1;
            }
        }
        if (!ok || !parse_record(record, &item) || !news_append(&fresh, &item)) {
            fprintf(stderr, "%s 第 %zu 行加载失败，请检查字段、重复编号或内存\n", path, row);
            ok = false;
            break;
        }
    }
    if (ferror(in)) ok = false;
    if (fclose(in) != 0) ok = false;
    // 全部记录成功后再移交所有权，避免用半份数据覆盖原链表
    if (ok) {
        news_clear(list);
        *list = fresh;
    } else {
        news_clear(&fresh);
    }
    return ok;
}

// 用新文件替换旧文件
bool replace_file(const char *tmp, const char *path)
{
#ifdef _WIN32
    return MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING) != 0;
#else
    return rename(tmp, path) == 0;
#endif
}

// 加载在用新闻
bool news_load(NewsList *list, const char *path)
{
    return load_records(list, path, false);
}

// 加载已删除的新闻
bool archive_load(NewsList *list)
{
    return load_records(list, "news_del.txt", true);
}
