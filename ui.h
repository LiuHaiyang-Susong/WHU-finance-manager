/* =====================================================================
 *  ui.h  ——  ui 模块：界面菜单与控制台交互
 *  ---------------------------------------------------------------------
 *  负责人：成员 D
 *  职责  ：控制台绘制封装、页面骨架、通用输入、主菜单与整体配色，
 *          以及"储蓄目标"页（艺术设计部分都在这）。
 *  说明  ：这里只放"函数声明 + 用法注释"，实现都在同名 .cpp 里；
 *          所有模块共用 common.h 里的数据类型、全局变量和工具函数。
 * ===================================================================== */

#ifndef PERSONAL_FINANCE_UI_H
#define PERSONAL_FINANCE_UI_H

#include "common.h"

/* =====================================================================
 *  对外接口（别的模块可以调用这些函数）
 * ===================================================================== */

/* 设置后续输出文字的颜色 */
void setTextColor(WORD c);

/* 恢复控制台默认颜色 */
void restoreDefaultColor(void);

/* 把光标移到第 y 行第 x 列（都从 0 开始） */
void moveCursorTo(int x, int y);

/* 清空指定整行（填满空格并恢复默认颜色），避免同一行再打印较短内容时留下旧文字尾巴 */
void clearConsoleRow(int row);

/* 清屏并把光标移到左上角 */
void clearScreen(void);

/* 初始化控制台：编码、标题、缓冲区与窗口大小 */
void initializeConsoleWindow(void);

/* 连续输出 count 个字符，用来画分隔线 */
void drawHorizontalLine(int n, char c);

/* 用指定颜色输出一段文字，输出完自动恢复默认色 */
void printColoredText(const char* s, WORD c);

/* 按显示宽度左对齐输出一列 */
void printLeftAligned(const char* s, int w);

/* 按显示宽度右对齐输出一列 */
void printRightAligned(const char* s, int w);

/* 把工作目录切换到 exe 所在目录，保证 data、backup 路径固定 */
void changeWorkingDirToExeFolder(void);

/* 读一行键盘输入并去掉换行 */
void readInputLine(char* textBuffer, int capacity);

/* 页面开头：清屏并画出顶部蓝色标题条 */
void beginPageFrame(const char* title);

/* 页面结尾：画底部提示条，并把光标停到命令输入行 */
void drawFooterHint(const char* hint);

/* 通用输入：显示标签与默认值，直接回车就采用默认值 */
void askTextField(const char* label, char* textBuffer, int capacity, const char* def);

/* 询问一个金额 */
Money askMoneyValue(const char* label, Money def);

/* 询问一个整数 */
int askIntegerValue(const char* label, int def);

/* 询问日期，自动规范成 YYYY-MM-DD；
   修复：defaultDate 为默认日期（为空则用今天），输错会要求重新输入 */
void askDateValue(const char* label, char* outputText, const char* defaultDate);

/* 询问"确认吗"，输入 y 返回 1 */
int askYesNo(const char* msg);

/* 画一条进度条或占比条，ratio 是 0 到 1 的比例 */
void drawProgressBar(int width, double ratio, WORD c);

/* 在指定行画一节的小标题，并向右延伸一条横线 */
void drawSectionHeaderAt(int row, const char* t);

/* 在当前行画一节的小标题，画完光标自动到下一行 */
void drawSectionHeader(const char* t);

/* 取当前光标所在行号 */
int getCurrentCursorRow(void);

/* 在屏幕中部弹一条带底色的提示，例如"保存成功" */
void showCenterToast(const char* msg);

/* 页面：储蓄目标（进度条与剩余金额） */
void showSavingGoalPage(void);

/* 主菜单：只有功能导航（顶栏显示时间、记录数、账户数与当前用户） */
void showMainMenuPage(void);

/* 页面：登录 / 注册 / 注销。返回登录成功的用户下标；用户选择退出程序时返回 -1 */
int showLoginPage(void);

#endif /* PERSONAL_FINANCE_UI_H */
