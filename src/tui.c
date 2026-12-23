#include "terminal.h"
#include "image.h"
#include "extra.h"
#include "tui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int columns = 80;
static bool color;

/* 设置文字样式 */
void tone(Tone style)
{
    ui_style(style);
}

/* 画一条分隔线 */
void rule(void)
{
    tone(MUTED);
    for (int i = 1; i < columns; ++i) ui_char('-');
    tone(NORMAL);
    ui_char('\n');
}

/* 清空页面并显示标题 */
void screen(const char *name)
{
    ui_reset();
    columns=ui_width();
    color=ui_color();
    tone(ACCENT);
    ui_text("  校园新闻发布管理系统");
    tone(NORMAL);
    ui_text(columns < 60 ? "\n  " : "    /    ");
    tone(EMPHASIS);
    ui_line(name);
    tone(NORMAL);
    rule();
}

/* 计算一个字符的字节数和显示宽度 */
static int glyph(const unsigned char *s, int *cells)
{
    unsigned char lead = s[0];
    int bytes = lead < 0x80 ? 1 : lead < 0xc2 ? 0 : lead < 0xe0 ? 2 :
                lead < 0xf0 ? 3 : lead <= 0xf4 ? 4 : 0;
    unsigned cp = bytes > 1 ? lead & (0x7f >> bytes) : lead;
    for (int i = 1; i < bytes; ++i) {
        if ((s[i] & 0xc0) != 0x80) { bytes = 0; break; }
        cp = (cp << 6) | (s[i] & 63);
    }
    /* 汉字一般占两列 */
    *cells = cp >= 0x300 && cp <= 0x36f ? 0 :
        ((cp >= 0x2e80 && cp <= 0xa4cf) || (cp >= 0xac00 && cp <= 0xd7a3)
         || (cp >= 0xf900 && cp <= 0xfaff) || (cp >= 0xff01 && cp <= 0xff60)
         || cp >= 0x1f300) ? 2 : 1;
    return bytes ? bytes : 1;
}

/* 计算一段文字占用的列数 */
static int width_of(const char *s, size_t length)
{
    int width = 0;
    for (size_t i = 0; i < length;) {
        int cells;
        i += glyph((const unsigned char *)s + i, &cells);
        width += cells;
    }
    return width;
}

/* 按列宽截取或补齐文字 */
static void field(const char *s, int limit, bool pad)
{
    if (limit <= 0) return;
    int used = 0;
    bool clipped = width_of(s, strlen(s)) > limit;
    while (*s) {
        int cells;
        int bytes = glyph((const unsigned char *)s, &cells);
        if (used + cells > limit - clipped) break;
        ui_bytes(s,bytes);
        used += cells;
        s += bytes;
    }
    if (clipped) { ui_text("…"); ++used; }
    if (pad) while (used++ < limit) ui_char(' ');
}

/* 显示快捷键，放不下时换行 */
void command_line(const char *commands)
{
    int used = 0;
    while (*commands) {
        const char *next = strstr(commands, "  ");
        if (!next) next = commands + strlen(commands);
        int width = width_of(commands, (size_t)(next - commands));
        if (used && used + 3 + width >= columns) { ui_char('\n'); used = 0; }
        if (used) { ui_text("   "); used += 3; }
        for (; commands < next; ++commands) {
            if (*commands == '[') tone(ACCENT);
            if ((unsigned char)*commands >= 128) {
                int cells;
                int len = glyph((const unsigned char *)commands,&cells);
                ui_bytes(commands,len);
                commands += len-1;
            } else ui_char(*commands);
            if (*commands == ']') tone(NORMAL);
        }
        used += width;
        while (*commands == ' ') ++commands;
    }
    ui_char('\n');
}

/* 按窗口宽度显示表头 */
void table_header(void)
{
    tone(MUTED);
    if (columns >= 68) ui_line("  编号  日期        分类  状态    发布人        标题");
    else if (columns >= 48) ui_line("  编号  日期        分类  状态    标题");
    else ui_line("  编号  分类  标题");
    tone(NORMAL);
}

/* 显示新闻配图 */
bool show_image(int id)
{
    return preview_image(id, color, columns);
}

/* 突出显示命中的关键字 */
void highlight(const char *text, const char *key, int limit)
{
    size_t len = strlen(key);
    const char *hit = len ? strstr(text, key) : NULL;
    bool clipped = limit > 0 && width_of(text, strlen(text)) > limit;
    // 标题过长时给省略号留一列
    int remaining = limit - clipped;
    const char *end = NULL;
    while (*text) {
        int cells;
        int bytes = glyph((const unsigned char *)text, &cells);
        if (limit > 0 && cells > remaining) break;
        if (text == hit) {
            if (color) tone(WARNING);
            else ui_text("【");
            end = hit + len;
        }
        ui_bytes(text,bytes);
        text += bytes;
        remaining -= cells;
        if (text == end) {
            if (color) tone(NORMAL);
            else ui_text("】");
            end = NULL;
            hit = strstr(text, key);
        }
    }
    if (end) {
        if (color) tone(NORMAL);
        else ui_text("】");
    }
    if (clipped) ui_text("…");
}

/* 显示一行新闻信息 */
void table_news(const App *app, const News *n, const char *key, bool hot)
{
    tone(ACCENT);
    ui_print("%6d  ", n->id);
    tone(NORMAL);
    if (columns >= 48) ui_print("%.10s  ", n->published[0] ? n->published : n->submitted);
    ui_print("%s  ", category_name(n->category));
    if (columns >= 48) {
        tone(n->status == PUBLISHED ? SUCCESS : n->status == PENDING ? WARNING : DANGER);
        ui_text(n->status == PUBLISHED ? "已发布" : n->status == PENDING ? "待审核" : "已驳回");
        tone(NORMAL);
        ui_text("  ");
    }
    if (columns >= 68) {
        field(account_name(app, n->author_id), 12, true);
        ui_text("  ");
    }
    int offset = columns >= 68 ? 48 : columns >= 48 ? 34 : 14;
    char badge[64] = "";
    if (hot) snprintf(badge, sizeof badge, "[热度 %zu] ", score(app,n->id));
    else if (!n->deleted_by && pinned(app,n->id)) strcpy(badge, "[置顶] ");
    tone(WARNING);
    ui_text(badge);
    tone(NORMAL);
    int room = columns - offset - 1 - width_of(badge, strlen(badge));
    highlight(n->title, key, room > 0 ? room : 1);
    ui_char('\n');
}

/* 根据条数和基准值画横条 */
static void bar(size_t value, size_t peak, int space)
{
    if (!peak || !value || space < 1) return;
    if (space > 48) space = 48;
    // 加 0.5 后取整，非零数据至少画一格
    int length = (int)((double)value / peak * space + 0.5);
    tone(ACCENT);
    for (int i = 0; i < (length ? length : 1); ++i) ui_text("▆");
    tone(NORMAL);
}

/* 统计各分类的条数和占比 */
void category_chart(const Row *head)
{
    size_t values[4] = {0}, total = 0;
    for (const Row *p = head; p; p = p->next) {
        ++values[p->item->category];
        ++total;
    }
    ui_print("当前查询结果共 %zu 条，含所有页。\n\n", total);
    ui_line("  分类    条数    占比   占总数的比例");
    for (int k = 1; k <= 3; ++k) {
        ui_print("  %s  %5zu  %5.1f%%  ", category_name((Category)k), values[k],
               total ? 100.0 * values[k] / total : 0.0);
        // 分类图以全部查询结果为基准
        bar(values[k], total, columns - 28);
        ui_char('\n');
    }
    if (!total) ui_line("没有符合条件的记录，请调整筛选条件。");
}

/* 按账号显示发稿量 */
void author_chart(const App *app, const AuthorCount *rows, size_t count)
{
    size_t peak = 0, active = 0, archived = 0;
    for (size_t i = 0; i < count; ++i) {
        size_t total = rows[i].active + rows[i].archived;
        if (peak < total) peak = total;
    }
    rule();
    bool narrow = columns < 60;
    ui_line(narrow ? "账号 / 在用 + 归档 = 合计" : "  编号  账号            在用  归档  合计    发稿量");
    for (size_t i = 0; i < count; ++i) {
        const AuthorCount *r = rows + i;
        size_t total = r->active + r->archived;
        ui_print("%6d  ", r->author_id);
        field(account_name(app, r->author_id), 14, true);
        if (narrow) ui_print("\n  %zu + %zu = %zu  ", r->active, r->archived, total);
        else ui_print("%6zu%6zu%6zu    ", r->active, r->archived, total);
        bar(total, peak, columns - (narrow ? 21 : 45));
        ui_char('\n');
        active += r->active;
        archived += r->archived;
    }
    rule();
    tone(EMPHASIS);
    ui_print("在用 %zu 条，归档 %zu 条，累计发布 %zu 条\n", active, archived, active + archived);
    tone(NORMAL);
}

/* 画出各月发稿量并标出最高值 */
void trend_chart(const size_t months[12])
{
    size_t total = 0, peak = 0;
    for (int i = 0; i < 12; ++i) {
        total += months[i];
        if (months[i] > peak) peak = months[i];
    }
    if (!peak) {
        ui_line("该年度没有已发布新闻。");
        return;
    }

    ui_print("全年发布 %zu 条，含已归档新闻。\n", total);
    ui_line("  月份    条数    发稿量");
    for (int i = 0; i < 12; ++i) {
        ui_print("  %02d 月 %6zu    ", i + 1, months[i]);
        // 最长的一条对应全年最高月
        bar(months[i], peak, columns - 30);
        if (months[i] == peak) {
            tone(EMPHASIS);
            ui_text("  最高");
            tone(NORMAL);
        }
        ui_char('\n');
    }
}
