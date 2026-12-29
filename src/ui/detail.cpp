#include "ui.hpp"
#include <sstream>

namespace campus {
using namespace ftxui;

// 中文段落按字形折行，保留原文换行和关键词高亮。
static void paragraphs(Elements& rows, const string& content, const string& key = "") {
    std::istringstream lines(content);
    string line;
    while (std::getline(lines, line)) {
        Elements glyphs;
        size_t pos = 0, match = key.empty() ? string::npos : line.find(key);
        for (auto& glyph : Utf8ToGlyphs(line)) {
            if (glyph.empty()) continue;
            auto cell = text(glyph == "\t" ? "    " : glyph);
            if (pos >= match) cell = cell | bold | underlined;
            glyphs.push_back(cell);
            pos += glyph.size();
            if (match != string::npos && pos >= match + key.size()) match = line.find(key, pos);
        }
        rows.push_back(glyphs.empty() ? text("") : hflow(std::move(glyphs)));
    }
}

void UI::reader(string title, Elements content, vector<Command> actions, Action paint) {
    auto body = vbox(std::move(content));
    auto offset = std::make_shared<int>(0);
    auto viewport = std::make_shared<Box>();
    Elements commands;
    for (auto& action : actions)
        commands.push_back(text(string(" [") + action.key + "] " + action.name + "  ") | bold);
    auto layout = Renderer([=] {
        int height = viewport->y_max - viewport->y_min + 1;
        *offset = std::clamp(*offset, 0, std::max(0, body->requirement().min_y - height));
        auto area = body | focusPosition(0, *offset + (height-1)/2) | vscroll_indicator | yframe
                         | reflect(*viewport) | flex;
        return vbox({heading(title), separator(), area, separator(),
                     commands.empty() ? text("") : hflow(commands),
                     text(" ↑↓ 滚动   PgUp/PgDn 翻页   Enter / Esc 返回列表") | dim}) | border;
    });
    show(layout | CatchEvent([=](Event e) {
        int step = std::max(1, viewport->y_max - viewport->y_min);
        if (e == Event::Return || e == Event::Escape) home();
        else if (e == Event::ArrowUp || (e.is_mouse() && e.mouse().button == Mouse::WheelUp)) --*offset;
        else if (e == Event::ArrowDown || (e.is_mouse() && e.mouse().button == Mouse::WheelDown)) ++*offset;
        else if (e == Event::PageUp) *offset -= step;
        else if (e == Event::PageDown) *offset += step;
        else if (e == Event::Home) *offset = 0;
        else if (e == Event::End) *offset = body->requirement().min_y;
        else for (const auto& action : actions)
            if (e == Event::Character(action.key)) { action.run(); return true; }
        return true;
    }), std::move(paint));
}

void UI::confirm_move(int id, bool restoring) {
    auto choice = std::make_shared<int>(0);
    auto toggle = Toggle(Values{" 取消 ", " 确认 "}, choice.get());
    string question = restoring ? "恢复此新闻及其原审核状态？" : "删除此新闻并移入回收站？";
    auto dialog = Renderer(toggle, [=] {
        return vbox({heading("确认操作", "#" + to_string(id)), text(" " + question + " ") | bold,
                     toggle->Render() | center, text(" ← → 选择   Enter 确认   Esc 取消 ") | dim}) | border | center;
    });
    show(dialog | CatchEvent([=](Event e) {
        if (e == Event::Escape) { home(); return true; }
        if (e == Event::Tab) { *choice = 1 - *choice; return true; }
        if (e != Event::Return) return false;
        if (!*choice) { home(); return true; }
        bool ok = restoring ? restore_news(&app, id) : archive_news(&app, id);
        if (app.recovery_needed) quit = true;
        else if (restoring) home(ok ? "新闻已恢复。" : "恢复失败。");
        else home(ok ? "新闻已归档。" : "归档失败，原稿保留。");
        return true;
    }));
}

void UI::detail(int id) {
    bool archived = view == ARCHIVE;
    const News* n = news_find(archived ? &app.archive : &app.news, id);
    if (!visible(&app, n)) { home("无效操作或新闻不存在。"); return; }
    Elements rows;
    paragraphs(rows, "#" + to_string(id) + "  " + n->title, filter.title);
    rows.push_back(text(string(category_name(n->category)) + "   作者 #" + to_string(n->author_id) +
        " " + account_name(&app, n->author_id) + "   " + status_name(n->status) + "   " +
        (*n->published ? n->published : n->submitted)) | ink(Color::Cyan));
    rows.push_back(separator());
    paragraphs(rows, n->content, filter.content);
    if (n->status == REJECTED) paragraphs(rows, string("驳回原因：") + n->reason);
    if (archived) paragraphs(rows, string("删除时间 ") + n->deleted + "  操作人 #" +
                             to_string(n->deleted_by) + " " + account_name(&app, n->deleted_by));

    vector<Command> actions;
    Action paint = article_image(*n, rows, actions);
    bool admin = is_admin(&app);
    if (app.current && n->status == PUBLISHED) {
        rows.push_back(separator());
        rows.push_back(text("读者评论") | bold);
        int shown = 0;
        for (auto c = app.comments; c; c = c->next) {
            if (c->news_id != id || (c->hidden && !admin)) continue;
            ++shown;
            paragraphs(rows, "#" + to_string(c->id) + "  " + account_name(&app, c->author_id)
                       + "  " + c->created + (c->hidden ? "  [已隐藏] " : "  ") + c->text);
        }
        if (!shown) rows.push_back(text("暂无评论。") | dim);
    }
    if (archived) {
        actions.push_back({'u', "恢复此稿", [=] { confirm_move(id, true); }});
    } else if (app.current) {
        if (admin || (can_submit(&app) && n->author_id == app.current->id && n->status == REJECTED))
            actions.push_back({'e', admin ? "编辑" : "修改重投", [=] { compose(id); }});
        if (admin) actions.push_back({'d', "删除归档", [=] { confirm_move(id, false); }});
        if (admin && n->status == PENDING) {
            actions.push_back({'y', "通过", [=] { home(review(&app, id, true, "") ? "审核已保存。" : "审核失败。"); }});
            actions.push_back({'r', "驳回", [=] {
                form("驳回稿件", {{"驳回原因"}}, [=](const Values& v) {
                    if (review(&app, id, false, v[0].c_str())) home("已驳回。");
                    else error = "请检查原因和文件权限。";
                });
            }});
        }
        if (n->status == PUBLISHED) {
            actions.push_back({'c', "评论", [=] {
                form("发表评论", {{"评论内容", "最多 511 字节"}}, [=](const Values& v) {
                    if (add_comment(&app, id, v[0].c_str())) home("评论已发布。");
                    else error = "评论无效或保存失败。";
                });
            }});
            if (admin) actions.push_back({'b', "隐藏评论", [=] {
                form("隐藏评论", {{"评论编号"}}, [=](const Values& v) {
                    if (hide_comment(&app, id, number(v[0].c_str()))) home("评论已隐藏。");
                    else error = "编号无效或保存失败。";
                });
            }});
        }
    }
    reader(archived ? "删除归档 · 回收站" : "新闻详情", rows, actions, paint);
}
} // namespace campus
