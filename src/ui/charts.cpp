#include "ui.hpp"
#include <cstdio>
#include <numeric>

namespace campus {
using namespace ftxui;

static Element bar(string label, size_t count, size_t peak, string note = "") {
    return hbox({text(" " + label) | size(WIDTH, EQUAL, 23),
                 text(to_string(count)) | bold | size(WIDTH, EQUAL, 7),
                 gauge(peak ? float(count)/peak : 0) | ink(Color::Cyan) | flex,
                 text("  " + note) | size(WIDTH, EQUAL, 11)});
}

void UI::distribution() {
    QueryResult result{};
    if (!query_news(&app, view, &filter, order, &result)) { home("查询失败。"); return; }
    size_t counts[CATEGORY_COUNT+1]{};
    for (size_t i = 0; i < result.count; ++i) ++counts[result.rows[i].item->category];
    free(result.rows);
    Elements rows = {text(" 当前查询结果共 " + to_string(result.count) + " 条，含所有页。"), separator()};
    for (int i = 1; i <= CATEGORY_COUNT; ++i) {
        char percent[20];
        std::snprintf(percent, sizeof percent, "%.1f%%", result.count ? counts[i]*100.0/result.count : 0);
        rows.push_back(bar(category_name(Category(i)), counts[i], result.count, percent));
    }
    reader("分类分布", rows);
}

void UI::statistics() {
    form("发稿统计", {{"发布日期", "留空不限，可输入年、月、日或起止日期，用 ~ 分隔"}}, [this](const Values& v) {
        DateRange dates{};
        if (!parse_range(v[0].c_str(), &dates)) { error = "日期无效或起止颠倒。"; return; }
        AuthorCount* authors;
        size_t count;
        if (!publication_counts(&app, dates, &authors, &count)) { error = "统计失败。"; return; }
        size_t peak = 0, active = 0, archived = 0;
        for (size_t i = 0; i < count; ++i) {
            active += authors[i].active;
            archived += authors[i].archived;
            peak = std::max(peak, authors[i].active + authors[i].archived);
        }
        Elements rows = {text(*dates.start ? string(dates.start) + " 至 " + dates.end : "全部日期"),
            text(" 在用 " + to_string(active) + " 条，归档 " + to_string(archived) +
                 " 条，累计发布 " + to_string(active + archived) + " 条") | bold, separator(),
            hbox({text(" 账号") | size(WIDTH, EQUAL, 23), text("合计"), filler(), text(" 在用 + 归档")})};
        for (size_t i = 0; i < count; ++i) {
            auto a = authors[i];
            rows.push_back(bar("#" + to_string(a.author_id) + " " + account_name(&app, a.author_id),
                               a.active + a.archived, peak, to_string(a.active) + " + " + to_string(a.archived)));
        }
        free(authors);
        reader(is_admin(&app) ? "全员发稿统计" : "本人发稿统计", rows);
    });
}

void UI::trend() {
    form("月度趋势", {{"年份", "输入四位年份"}}, [this](const Values& v) {
        size_t months[12]{};
        if (!monthly_counts(&app, v[0].c_str(), months)) { error = "年份无效。"; return; }
        auto peak = *std::max_element(months, months + 12);
        auto total = std::accumulate(months, months + 12, size_t(0));
        Elements rows = {text(" 全年发布 " + to_string(total) + " 条，含已归档新闻。"), separator()};
        for (int i = 0; i < 12; ++i)
            rows.push_back(bar(to_string(i+1) + " 月", months[i], peak, peak && months[i] == peak ? "最高" : ""));
        reader(v[0] + " 年月度趋势", rows);
    });
}
} // namespace campus
