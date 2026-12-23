# 校园新闻系统 · 读懂一次操作

八组 C 实验直接调用[正式版源码](../src)。每组只改变一个条件。学习目标是能从一次操作追到具体判断、内存变化和文件写入，并解释失败时系统处于什么状态。

## 第一次练习

在项目根目录打开终端，使用与[正式版](../README.md)相同的编译依赖。先跑第一组。

~~~sh
cd practice
./run.sh 1
~~~

打开 [01.c](labs/01.c)，找到 if (alt) 这一行。先猜一下，如果第二篇新闻与第一篇编号相同，第二次尾插后有几个节点？再按第二篇的编号删除，尾指针指向哪里？

~~~sh
./run.sh 1 alt
~~~

画出两次运行的链表，再到 [news.c](../src/news.c) 找出决定结果的条件。把删除目标从 b.id 改成 a.id，预测原始组剩下哪个节点，重新运行验证。每次运行都会重新编译。

**每组都按这个方法做。** 把命令中的 1 换成对应编号，先跑原始组，预测变更组，运行核对，最后自己改一处输入。记下预测、实际结果、决定结果的代码和下一个想验证的问题。做完再看[参考解释](核对.md)。

## 八组实验

左侧文件负责准备场景和观察结果，具体实现沿右侧链接阅读。逻辑值 1 表示真，0 表示假。

| 实验 | 先预测 | 在正式版中追踪 |
| --- | --- | --- |
| [1 节点与副本](labs/01.c) | 重复编号会怎样影响删除？清空局部标题会改变节点吗？ | [News 和 NewsList](../include/model.h) → [news_append、news_remove](../src/news.c) |
| [2 文件与内存](labs/02.c) | 在正确记录后追加一行坏数据，原表会变空、只剩一条，还是保持原样？ | [news_save、put_text、load_records](../src/storage.c)，对照副本里的 one.txt |
| [3 投稿与回滚](labs/03.c) | 临时文件已存在时，尾插发生了吗？哪两行代码能证明？ | [submit](../src/workflow.c) → [prepare_file](../src/storage.c) → [news_remove](../src/news.c) |
| [4 身份与审核](labs/04.c) | 管理员改为驳回后，作者和访客各能看到什么？作者还会收到消息吗？ | [login、can_submit](../src/user.c) → [visible、review](../src/workflow.c) → [notify_author、mark_read](../src/extra.c) |
| [5 评论与归档](labs/05.c) | 每页从 4 条改成 5 条，恢复后评论数量会变吗？归档时哪些记录需要移动？ | [add_comment](../src/comment.c) → [set_settings](../src/settings.c) → [archive_news、restore_news](../src/workflow.c) |
| [6 查询与统计](labs/06.c) | 改成降序后，前两条编号、图表和月发布量分别怎么变？ | [matches、sort_rows、monthly_counts](../src/query.c) → [category_chart](../src/tui.c) |
| [7 收藏与图片](labs/07.c) | 阅读一次、收藏再取消，热度能回到起点吗？置顶和图片各属于哪条新闻？ | [score、toggle_star、set_pin](../src/extra.c) → [attach_image](../src/image.c)，检查 extras.txt 和 images/30.png |
| [8 启动与恢复](labs/08.c) | 在用表和归档表出现相同编号，只有标题不同，能自动删除其中一条吗？ | [commit_deletion](../src/storage.c) → [reconcile](../src/workflow.c) → [main](../src/main.c) |

## 界面练习与综合自测

运行 `./run.sh ui` 进入使用独立副本的正式版。记下首页第一条新闻的编号，按 n 翻页，选中另一条新闻并回车，核对详情编号。返回首页后按 q 退出。

1. 对照[实验入口](labs/main.c)和[正式入口](../src/main.c)，圈出加载数据、启动界面、释放内存的位置。如果评论加载失败，还会执行哪些函数？
2. 在 [ui_home](../src/terminal.c) 找到按键、选中行和编号的转换。沿 [console_run 和 detail](../src/console.c) 追到 [table_news 和 highlight](../src/tui.c)。解释为什么翻页后不能直接把行号当成新闻编号。
3. 用第 4 组的稿件串起投稿、审核、查询、打开详情。假设在管理员审核前才出现第 3 组的临时文件冲突，画出此时的链表、文件和访客可见性。找到恢复旧值的代码，再与新增失败比较。

## 运行说明

- [run.sh](run.sh) 每次在 practice/build/trial.* 创建新副本，输出第一行给出目录名。实验之间互不继承修改。需要看文件时打开对应目录。请用脚本运行，程序按当前目录读写数据。
- `./run.sh all` 依次验证 16 个场景。第 2、3、8 组的 alt 会故意触发格式错误、临时文件重名和归档冲突。脚本遇到未预期的失败会停止。
- 第 5、6 组的数量检查基于项目自带数据。若你改了正式版样例数据或主动改变了筛选条件，请同时检查实验末尾的预期值。
