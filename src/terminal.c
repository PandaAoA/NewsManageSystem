#define _XOPEN_SOURCE_EXTENDED 1
#include <limits.h>
#include "terminal.h"
#include "extra.h"
#include "tui.h"
#include <ncurses.h>
#include <locale.h>
#include <strings.h>
#include <openssl/evp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>
#include <wctype.h>

/* 用 paper 存放一屏显示不完的内容。 */
static WINDOW *paper;
static bool colored;
static int width = 80;
static int side, cursor;
static bool menu_focus, cancelled, entered;

/* 一次只打开一篇新闻，记录配图在正文中的起始行。 */
static struct {
    unsigned char *rgb;
    int width, height, top, cols, rows;
    int screen_row, screen_col, shown_rows, shown_cols;
} photo;

/* 只删除本程序显示的图片，保留终端中的其他图片 */
static void hide_photo(void)
{
    if (!photo.shown_rows) return;
    fputs("\033_Ga=d,d=I,i=73149,q=2;\033\\", stdout);
    fflush(stdout);
    photo.shown_rows = 0;
}

/* 离开详情页时释放缩略图 */
static void clear_photo(void)
{
    hide_photo();
    free(photo.rgb);
    photo.rgb = NULL;
}

/* 未知终端先用字符预览，也可以用环境变量手动选择 */
static bool supports_kitty(void)
{
    if (!paper) return false;
    const char *mode = getenv("NEWS_IMAGE");
    if (mode && *mode && strcmp(mode,"auto")) return !strcmp(mode,"kitty");
    if (getenv("TMUX") || getenv("STY")) return false;
    const char *name = getenv("TERM_PROGRAM");
    return getenv("KITTY_WINDOW_ID") || getenv("OTTY_PANE_ID") ||
           !strcmp(getenv("TERM"),"xterm-kitty") ||
           (name && (!strcasecmp(name,"otty") || !strcasecmp(name,"wezterm") ||
                     !strcasecmp(name,"ghostty") || !strcasecmp(name,"kitty")));
}

/* 保留实际像素，正文中只留出显示所需的行数 */
bool ui_picture(const unsigned char *rgb, int w, int h, int cols, int rows)
{
    if (!supports_kitty() || !rgb || w < 1 || h < 1 || cols < 1 || rows < 1)
        return false;
    clear_photo();
    // 正文不长时尽量把整张图放在首屏，长正文仍可滚动查看
    int room = LINES-6-getcury(paper);
    if (room>=5 && room<rows) {
        cols = (cols*room+rows-1)/rows;
        rows = room;
    }
    // 大图只取预览需要的分辨率，原文件仍可按 i 打开
    int pw = w < cols*16 ? w : cols*16;
    int ph = h < rows*32 ? h : rows*32;
    photo.rgb = malloc((size_t)pw*ph*3);
    if (!photo.rgb) return false;
    for (int y=0; y<ph; ++y) {
        size_t line = (size_t)y*h/ph*w;
        for (int x=0; x<pw; ++x)
            memcpy(photo.rgb + 3*(y*pw+x), rgb + 3*(line+(size_t)x*w/pw), 3);
    }
    photo.width=pw;
    photo.height=ph;
    photo.top=getcury(paper);
    photo.cols=cols;
    photo.rows=rows;
    for (int i=0; i<rows; ++i) ui_char('\n');
    return true;
}

/* 只发送正文中可见的像素，滚动时不覆盖状态栏 */
static void draw_photo(int offset, int horizontal, int height)
{
    if (!photo.rgb) return;
    int top=photo.top-offset;
    int row=top<0 ? 0 : top;
    int end=top+photo.rows;
    if (end>height) end=height;
    int cols=photo.cols-horizontal;
    if (cols>COLS-4) cols=COLS-4;
    int rows=end-row;
    if (rows<=0 || cols<=0) { hide_photo(); return; }
    if (photo.shown_rows==rows && photo.shown_cols==cols &&
        photo.screen_row==top && photo.screen_col==horizontal) return;
    hide_photo();

    int x0=horizontal*photo.width/photo.cols;
    int y0=(row-top)*photo.height/photo.rows;
    int x1=((horizontal+cols)*photo.width+photo.cols-1)/photo.cols;
    int y1=((end-top)*photo.height+photo.rows-1)/photo.rows;
    // 终端坐标从 1 开始，正文上面一行、左边两列留给边框
    printf("\0337\033[%d;3H",row+2);
    printf("\033_Ga=T,f=24,i=73149,q=2,C=1,s=%d,v=%d,c=%d,r=%d,",
           x1-x0,y1-y0,cols,rows);
    // 每 3072 字节 RGB 编码后正好是 4096 个 Base64 字符
    unsigned char data[3072], encoded[4097];
    int used=0;
    for (int y=y0; y<y1; ++y) {
        for (int x=x0; x<x1; ++x) {
            memcpy(data+used,photo.rgb+3*(y*photo.width+x),3);
            used+=3;
            bool last = y==y1-1 && x==x1-1;
            if (used<3072 && !last) continue;
            EVP_EncodeBlock(encoded,data,used);
            printf("m=%d;%s\033\\",!last,encoded);
            if (!last) fputs("\033_G",stdout);
            used=0;
        }
    }
    fputs("\0338",stdout);
    fflush(stdout);
    photo.screen_row=top;
    photo.screen_col=horizontal;
    photo.shown_rows=rows;
    photo.shown_cols=cols;
}

/* 判断是否使用交互界面 */
bool ui_active(void) { return paper != NULL; }

/* 判断当前能否显示颜色 */
bool ui_color(void) { return colored; }

/* 取得正文可用的列数 */
int ui_width(void) { return width; }

/* 初始化终端和颜色 */
bool ui_start(void)
{
    const char *term = getenv("TERM");
    if (!isatty(0) || !isatty(1) || !term || !strcmp(term,"dumb")) return true;
    setlocale(LC_ALL, "");
    if (!getenv("ESCDELAY")) setenv("ESCDELAY","100",0);
    if (!initscr()) return false;
    // 连续输入时也要完成本次绘制，防止上一页的文字残留
    typeahead(-1);
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);
    if (!getenv("NO_COLOR") && has_colors() && start_color() == OK) {
        int bg = use_default_colors() == OK ? -1 : COLOR_BLACK;
        init_pair(1, COLOR_CYAN, bg);
        init_pair(2, COLOR_GREEN, bg);
        init_pair(3, COLOR_YELLOW, bg);
        init_pair(4, COLOR_RED, bg);
        init_pair(5, COLOR_BLACK, COLOR_CYAN);
        // 奶油色背景，选中行用杏色
        if (COLORS >= 256) {
            init_pair(1, 130, 230);
            init_pair(2, 22, 230);
            init_pair(3, 94, 230);
            init_pair(4, 124, 230);
            init_pair(5, 52, 216);
            init_pair(6, 235, 230);
            bkgd(COLOR_PAIR(6));
        }
        colored = true;
    }
    /* 正文和评论放在同一页中滚动 */
    paper = newpad(256, 112);
    if (!paper) { endwin(); return false; }
    if (colored && COLORS >= 256) wbkgd(paper,COLOR_PAIR(6));
    ui_reset();
    return true;
}

/* 关闭界面，还原终端 */
void ui_stop(void)
{
    if (!paper) return;
    clear_photo();
    delwin(paper);
    paper = NULL;
    curs_set(1);
    endwin();
}

/* 清空页面并重新计算宽度 */
void ui_reset(void)
{
    if (!paper) return;
    clear_photo();
    width = COLS > 116 ? 112 : COLS < 28 ? 24 : COLS-4;
    cancelled=entered=false;
    werase(paper);
    wresize(paper, 256, width);
    wmove(paper,0,0);
    wattrset(paper,A_NORMAL);
}

/* 设置文字颜色和样式 */
void ui_style(int style)
{
    if (!paper) return;
    static const int pairs[] = {0,0,1,2,3,0,4};
    int attr = style == MUTED ? (colored ? A_NORMAL : A_DIM) : style == NORMAL ? A_NORMAL : A_BOLD;
    if (colored) attr |= COLOR_PAIR(pairs[style]);
    if (style == WARNING) attr |= A_REVERSE;
    wattrset(paper,attr);
}

/* 按指定字节数输出文字 */
void ui_bytes(const char *s, int n)
{
    if (!paper) { fwrite(s,1,(size_t)n,stdout); return; }
    /* 分段写入，注意不要截断中文 */
    while (n > 0) {
        int part = n > 128 ? 128 : n;
        while (part < n && part && (s[part] & 0xc0) == 0x80) --part;
        if (!part) part = 1;
        if (getcury(paper)+part+2 >= getmaxy(paper) &&
            wresize(paper, getmaxy(paper)*2, getmaxx(paper)) == ERR) return;
        waddnstr(paper,s,part);
        s += part;
        n -= part;
    }
}

/* 输出字符串 */
void ui_text(const char *s) { ui_bytes(s,(int)strlen(s)); }

/* 输出一个字符 */
void ui_char(int c) { char ch = (char)c; ui_bytes(&ch,1); }

/* 输出一行文字 */
void ui_line(const char *s) { ui_text(s); ui_char('\n'); }

/* 按格式输出文字 */
void ui_print(const char *format, ...)
{
    char buf[2048];
    va_list ap;
    va_start(ap,format);
    vsnprintf(buf,sizeof buf,format,ap);
    va_end(ap);
    ui_text(buf);
}

/* 用终端颜色显示一个像素 */
void ui_pixel(int r, int g, int b)
{
    if (!colored) { ui_char(" .:-=+*#%@"[(3*r+6*g+b)/256]); return; }
    int index = COLORS >= 256 && COLOR_PAIRS >= 224 ?
        16+36*(r*5/255)+6*(g*5/255)+b*5/255 : (r>=128)+2*(g>=128)+4*(b>=128);
    short pair = (short)(index+8);
    if (pair >= COLOR_PAIRS || init_pair(pair,COLOR_WHITE,index)==ERR) {
        ui_char(" .:-=+*#%@"[(3*r+6*g+b)/256]);
        return;
    }
    wattrset(paper,COLOR_PAIR(pair));
    ui_char(' ');
    wattrset(paper,A_NORMAL);
}

/* 在指定宽度内显示文字 */
static void label(int y,int x,int room,const char *s)
{
    if (room <= 0 || y >= LINES || x >= COLS) return;
    const char *p = s;
    while (*p) {
        wchar_t ch;
        int len = (int)mbtowc(&ch,p,MB_CUR_MAX);
        if (len <= 0) break;
        int cells = wcwidth(ch);
        if (cells < 0 || cells > room) break;
        room -= cells;
        p += len;
    }
    if (p != s) mvaddnstr(y,x,s,(int)(p-s));
}

/* 绘制一行背景并突出选中项 */
static void stripe(int y,int x,int len,bool selected)
{
    attrset(selected ? (colored ? COLOR_PAIR(5)|A_BOLD : A_REVERSE) : A_NORMAL);
    mvhline(y,x,' ',len);
}

/* 设置标题的显示样式 */
static void accent(void)
{
    attrset(A_BOLD | (colored ? COLOR_PAIR(1) : 0));
}

/* 窗口太小时提示调整尺寸 */
static bool enough_space(void)
{
    while (LINES < 15 || COLS < 54) {
        erase();
        mvaddstr(0,0,"Resize to 54 x 15 or press q");
        int k=getch();
        if (k=='q' || k==ERR) return false;
    }
    return true;
}

/* 确认删除或恢复操作 */
static bool confirm_action(const char *prompt, char *buf, size_t cap)
{
    bool yes = false;
    for (;;) {
        if (!enough_space()) return false;
        int y=LINES/2-3, x=(COLS-50)/2;
        WINDOW *dialog=newwin(7,50,y,x);
        if (!dialog) return false;
        if (colored && COLORS >= 256) wbkgd(dialog, COLOR_PAIR(6));
        keypad(dialog,TRUE);
        box(dialog,0,0);
        mvwaddstr(dialog,1,3,"确认操作");
        mvwaddstr(dialog,2,3,strstr(prompt,"恢复") ? "恢复此新闻及其原审核状态？" : "删除此新闻并移入回收站？");
        mvwaddstr(dialog,4,8,"  取消  ");
        mvwaddstr(dialog,4,31,"  确认  ");
        mvwchgat(dialog,4,yes?31:8,8,A_REVERSE,0,NULL);
        int key=wgetch(dialog);
        delwin(dialog);
        if (key==KEY_LEFT || key==KEY_RIGHT || key=='\t') yes=!yes;
        if (key==27 || key==ERR) return false;
        if (key=='\n' || key==KEY_ENTER) {
            if (yes) snprintf(buf,cap,"YES");
            return yes;
        }
    }
}

/* 把一个输入字符追加到缓冲区 */
static void append_char(char *buf,size_t cap,size_t *used,wint_t key,bool *invalid)
{
    char bytes[MB_LEN_MAX];
    int len=wctomb(bytes,(wchar_t)key);
    if (len<=0 || *used+(size_t)len>=cap) { *invalid=true; return; }
    memcpy(buf+*used,bytes,(size_t)len);
    *used+=(size_t)len;
    buf[*used]=0;
}

/* 显示输入框，处理输入和滚动 */
bool ui_prompt(const char *prompt, char *buf, size_t cap, bool hidden)
{
    if (!enough_space()) return false;
    bool pause = *prompt=='\n' || !strncmp(prompt,"回车返回",strlen("回车返回"));
    if (pause && cancelled) { cancelled=false; return true; }
    bool confirm = strstr(prompt,"YES") != NULL;
    const char *message = confirm ? "方向键切换，Enter 确认" : prompt;
    size_t used=strlen(buf);
    int offset = entered ? getcury(paper) : 0, horizontal = 0;
    // 切换表单时重画边框和正文，输入单个字符时只更新变化处
    clearok(curscr, TRUE);
    hide_photo();
    bool invalid=false;
    for (;;) {
        if (!enough_space()) return false;
        // 预留边框、输入和提示的位置
        int height=LINES-5, bottom=getcury(paper)-height+1;
        if (bottom<0) bottom=0;
        if (offset>bottom) offset=bottom;
        if (horizontal > width-COLS+4) horizontal = width-COLS+4;
        if (horizontal<0) horizontal=0;
        erase();
        attrset(A_NORMAL);
        box(stdscr,0,0);
        accent();
        label(LINES-4,2,COLS-4,pause ? "Enter 返回列表" : message);
        attrset(colored && COLORS >= 256 ? COLOR_PAIR(1) : A_DIM);
        char tips[128];
        snprintf(tips,sizeof tips,"↑↓ 滚动  PgUp/PgDn 翻页  Esc 返回  %d/%d",offset+1,bottom+1);
        label(LINES-2,2,COLS-4,invalid ? "输入超出长度限制，请退格修改" : tips);
        attrset(A_NORMAL);
        char display[8192];
        const char *tail=buf+used;
        int cells=0, stars=0;
        // 从后往前找能完整显示的第一个字符
        while (tail>buf) {
            const char *p=tail-1;
            while (p>buf && (*p & 0xc0)==0x80) --p;
            wchar_t wc;
            int w=hidden || mbtowc(&wc,p,MB_CUR_MAX)<=0 ? 1 : wcwidth(wc);
            if (cells+w>COLS-9) break;
            cells+=w;
            ++stars;
            tail=p;
        }
        if (hidden) { memset(display,'*',(size_t)stars); display[stars]=0; tail=display; }
        if (!pause) {
            mvaddstr(LINES-3,2,"> ");
            label(LINES-3,4,COLS-7,tail);
        }
        wnoutrefresh(stdscr);
        pnoutrefresh(paper,offset,horizontal,1,2,height,COLS-3);
        setsyx(LINES-3,4+cells);
        curs_set(!pause && !confirm);
        doupdate();
        if (confirm) {
            cancelled=!confirm_action(prompt,buf,cap);
            return !cancelled;
        }
        draw_photo(offset,horizontal,height);
        wint_t key;
        int status=get_wch(&key);
        if (status==ERR || key==27) { cancelled=true; curs_set(0); return false; }
        /* 先判断是不是方向键，再处理普通字符 */
        if (status==OK && key>=KEY_MIN) {
            if (!pause && iswprint(key)) append_char(buf,cap,&used,key,&invalid);
            continue;
        }
        if (key==KEY_RESIZE) { hide_photo(); clearok(curscr, TRUE); continue; }
        if (key==KEY_UP || key==KEY_PPAGE) {
            offset -= key==KEY_UP?1:height;
            if (offset<0) offset=0;
        } else if (key==KEY_DOWN || key==KEY_NPAGE) offset+=key==KEY_DOWN?1:height;
        else if (key==KEY_LEFT && horizontal>0) --horizontal;
        else if (key==KEY_RIGHT) ++horizontal;
        else if (key=='\n' || key=='\r' || key==KEY_ENTER) {
            if (invalid) continue;
            curs_set(0);
            if (!pause) {
                entered=true;
                ui_text(prompt);
                ui_line(hidden ? "********" : buf);
            }
            return true;
        } else if (key==KEY_BACKSPACE || key==127 || key==8) {
            invalid=false;
            if (used) {
                do { --used; } while (used && (buf[used]&0xc0)==0x80);
                buf[used]=0;
            }
        } else if (!pause && status==OK && iswprint(key)) {
            append_char(buf,cap,&used,key,&invalid);
        }
    }
}

typedef struct { const char *key, *name; } Entry;

/* 显示菜单和新闻列表，返回用户选择的命令 */
bool ui_home(const App *app, View view, const char *title, const NewsFilter *filter,
             Settings order, size_t *page, char cmd[32])
{
    // 先放公共选项，再按身份补充菜单
    clear_photo();
    Entry nav[24]={{"h","新闻首页"}};
    int count=1;
    if (!app->current) nav[count++]=(Entry){"l","账号登录"};
    else {
        const Entry common[]={{"f","组合查询"},{"o","临时排序"},{"c","清除筛选"},
            {"w","我的收藏"},{"b","校园热榜"},{"m","我的稿件"},{"in","消息中心"},
            {"g","发稿统计"},{"y","月度趋势"},{"v","分类分布"}};
        for (size_t i=0;i<sizeof common/sizeof *common;++i) nav[count++]=common[i];
        if (can_submit(app)) nav[count++]=(Entry){"a",is_admin(app)?"直接发布":"投稿"};
        if (is_admin(app)) {
            const Entry admin[]={{"r","待审核"},{"t","全部稿件"},{"z","回收站"},
                {"u","账号管理"},{"k","分类管理"},{"s","系统设置"}};
            for (size_t i=0;i<sizeof admin/sizeof *admin;++i) nav[count++]=admin[i];
        }
        nav[count++]=(Entry){"x","退出登录"};
    }
    nav[count++]=(Entry){"q","退出系统"};
    if (side>=count) side=0;
    Row *rows=NULL;
    if (!query_news(app,view,filter,order,&rows)) return false;
    int total=0;
    for (Row *r=rows;r;r=r->next) ++total;
    cmd[0]=0;
    clearok(curscr, TRUE);
    size_t last_page = *page;
    while (enough_space()) {
        int limit=LINES-8;
        if (limit>app->settings.page_size) limit=app->settings.page_size;
        // 空列表也保留一页，避免页码变成 1/0
        int pages=total ? (total-1)/limit+1 : 1;
        if (*page>=(size_t)pages) *page=pages-1;
        if (last_page != *page) clearok(curscr, TRUE);
        last_page = *page;
        int start=(int)*page*limit, shown=total-start;
        if (shown>limit) shown=limit;
        if (cursor>=shown) cursor=shown ? shown-1 : 0;
        erase();
        stripe(0,0,COLS,true);
        mvaddstr(0,2,"校园新闻发布管理系统");
        if (app->current) {
            label(0,26,COLS-42,app->current->name);
            mvprintw(0,COLS-15,"未读 %d",unread(app));
        } else mvaddstr(0,COLS-12,"访客模式");
        attrset(colored && COLORS >= 256 ? COLOR_PAIR(1) : A_DIM);
        mvvline(1,17,ACS_VLINE,LINES-3);
        mvhline(LINES-3,0,ACS_HLINE,COLS);
        accent();
        mvaddstr(1,2,app->current ? (is_admin(app)?"管理员":"普通用户") : "菜单");
        int visible=LINES-6, first=side>=visible ? side-visible+1 : 0;
        for (int i=first;i<count && i<first+visible;++i) {
            int y=3+i-first;
            stripe(y,0,17,menu_focus && i==side);
            mvprintw(y,1,"%-2s  %s",!strcmp(nav[i].key,"in")?"i":nav[i].key,nav[i].name);
        }
        accent();
        mvprintw(1,19,"%s  ·  %d 条",title,total);
        mvprintw(1,COLS-12,"%d/%d 页",(int)*page+1,pages);
        attrset(colored && COLORS >= 256 ? COLOR_PAIR(1) : A_DIM);
        char summary[1024];
        snprintf(summary,sizeof summary,"%s%s%s%s%s%s%s%s%s%s%s",
            view==HOT?"热度优先  ":"",order.by_author?"发布人":"日期",order.descending?"降序":"升序",
            filter->category?"  ":"",filter->category?category_name((Category)filter->category):"",
            filter->title[0]?"  标题 ":"",filter->title,filter->content[0]?"  正文 ":"",
            filter->content,filter->dates.start[0]?"  ":"",filter->dates.start);
        if (*filter->dates.start) snprintf(summary+strlen(summary),sizeof summary-strlen(summary),"~%s",filter->dates.end);
        label(2,19,COLS-20,summary);
        bool wide=COLS>=84;
        mvaddstr(4,19,wide ? "编号    日期        分类  标题" : "编号    标题");
        int selected=0;
        Row *r=rows;
        for (int i=0;i<start;++i) r=r->next;
        if (!shown) mvaddstr(6,19,"暂无记录，按 h 返回首页");
        for (int i=0;i<shown;++i,r=r->next) {
            const News *n=r->item;
            if (i==cursor) selected=n->id;
            int y=5+i;
            stripe(y,18,COLS-19,!menu_focus && i==cursor);
            mvprintw(y,19,"%-7d",n->id);
            if (wide) mvprintw(y,27,"%.10s  %s",*n->published?n->published:n->submitted,category_name(n->category));
            int x=wide?45:27;
            char name[384];
            const char *badge=n->status==PENDING?"[待审] ":n->status==REJECTED?"[驳回] ":
                !n->deleted_by && pinned(app,n->id)?"[置顶] ":"";
            if (view==HOT) snprintf(name,sizeof name,"[%zu] %s",score(app,n->id),n->title);
            else snprintf(name,sizeof name,"%s%s",badge,n->title);
            label(y,x,COLS-x-1,name);
            if (*filter->title) {
                const char *match=strstr(name,filter->title);
                if (match) {
                    int left=0, length=0;
                    for (const char *p=name; p<match+strlen(filter->title);) {
                        wchar_t ch;
                        int bytes=mbtowc(&ch,p,MB_CUR_MAX);
                        if (bytes<=0) break;
                        if (p<match) left+=wcwidth(ch);
                        else length+=wcwidth(ch);
                        p+=bytes;
                    }
                    if (length>0 && left+length<COLS-x)
                        mvchgat(y,x+left,length,A_BOLD|A_UNDERLINE,
                                colored ? (!menu_focus && i==cursor ? 5 : 3) : 0,NULL);
                }
            }
        }
        attrset(A_NORMAL);
        label(LINES-2,1,COLS-2,"Tab 切换   ↑↓ 选择   Enter 打开   n/p 翻页   q 退出");
        attrset(colored && COLORS >= 256 ? COLOR_PAIR(1) : A_DIM);
        label(LINES-1,1,COLS-2,menu_focus?"方向键选择菜单，按右键返回列表":
              app->current?"输入编号后回车阅读   i 消息   Esc 首页":"输入编号后回车阅读   l 登录   Esc 首页");
        attrset(A_NORMAL);
        int k=getch();
        if (k==KEY_RESIZE) { clearok(curscr, TRUE); continue; }
        if (k=='\t' || k==KEY_LEFT || k==KEY_RIGHT) {
            menu_focus=k=='\t'?!menu_focus:k==KEY_LEFT;
            continue;
        }
        if (k==KEY_UP || k==KEY_DOWN) {
            int delta=k==KEY_UP?-1:1;
            if (menu_focus) side=(side+count+delta)%count;
            else if (cursor+delta>=0 && cursor+delta<shown) cursor+=delta;
            else if (delta>0 && *page+1<(size_t)pages) { ++*page; cursor=0; }
            else if (delta<0 && *page) { --*page; cursor=limit-1; }
            continue;
        }
        if (k=='n' || k==KEY_NPAGE || k=='p' || k==KEY_PPAGE) {
            if ((k=='n' || k==KEY_NPAGE) && *page+1<(size_t)pages) ++*page;
            if ((k=='p' || k==KEY_PPAGE) && *page) --*page;
            cursor=0;
            continue;
        }
        if (k==ERR) break;
        if (k=='\n' || k==KEY_ENTER) {
            // 回车时返回菜单命令或选中新闻的实际编号
            if (menu_focus) strcpy(cmd,nav[side].key);
            else if (selected) snprintf(cmd,32,"%d",selected);
        } else if (k>='0' && k<='9') {
            screen("按编号阅读");
            cmd[0]=(char)k;
            cmd[1]=0;
            if (!ui_prompt("新闻编号",cmd,32,false)) cmd[0]=0;
        } else if (k==27) strcpy(cmd,"h");
        else for (int j=0;j<count;++j)
            if (k==nav[j].key[0]) strcpy(cmd,nav[j].key);
        if (*cmd) break;
    }
    free_rows(rows);
    if (!*cmd) return false;
    menu_focus=false;
    if (strchr("hwmrtzblxfco",*cmd)) cursor=0;
    if (*cmd=='x' || *cmd=='l') side=0;
    screen(title);
    return true;
}
