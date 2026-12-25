/* =====================================================================
 *  ui.cpp  ——  ui 模块：界面菜单与控制台交互
 *  ---------------------------------------------------------------------
 *  负责人：成员 D
 *  职责  ：控制台绘制封装、页面骨架、通用输入、主菜单与整体配色，
 *          以及"储蓄目标"页（艺术设计部分都在这）。
 *  依赖  ：common.h（类型与工具）、core.h、stat.h、data.h（页面负责调用，不直接改数据）
 * ===================================================================== */

/* 四个模块的头文件统一包含：页面会跨模块调用，写全避免漏声明 */
#include "common.h"
#include "core.h"
#include "stat.h"
#include "data.h"
#include "ui.h"

/* =====================================================================
 *  零、控制台句柄与全局状态
 * ===================================================================== */
HANDLE consoleOutputHandle = NULL; /* 标准输出句柄，改颜色、移光标都用它 */
WORD consoleNormalAttribute = 1;   /* 控制台默认文字属性，用于恢复颜色 */

int screenColumnCount = SCREEN_WIDTH_CHARS;
int screenRowCount = SCREEN_HEIGHT_CHARS;
/* =====================================================================
 *  一、控制台绘制的底层封装
 * ===================================================================== */

/* 设置后续输出文字的颜色 */
void setTextColor(WORD c)
{
    SetConsoleTextAttribute(consoleOutputHandle, c);
}

/* 恢复控制台默认颜色 */
void restoreDefaultColor(void)
{
    SetConsoleTextAttribute(consoleOutputHandle, consoleNormalAttribute);
}

/* 把光标移到第 y 行第 x 列（都从 0 开始） */
void moveCursorTo(int x, int y)
{
    COORD p;
    p.X = (SHORT)x;
    p.Y = (SHORT)y;
    SetConsoleCursorPosition(consoleOutputHandle, p);
}

/* 清屏并把光标移到左上角 */
void clearScreen(void)
{
    CONSOLE_SCREEN_BUFFER_INFO bi;
    COORD home = {0, 0};
    DWORD n;
    int total;
    GetConsoleScreenBufferInfo(consoleOutputHandle, &bi);
    total = bi.dwSize.X * bi.dwSize.Y;
    FillConsoleOutputCharacterA(consoleOutputHandle, ' ', total, home, &n);
    FillConsoleOutputAttribute(consoleOutputHandle, consoleNormalAttribute, total, home, &n);
    SetConsoleCursorPosition(consoleOutputHandle, home);
}

/* 清空指定整行（填满空格并恢复默认颜色），不移动光标；
   修复：同一行再打印较短文字时，先清整行，避免旧文字尾巴残留 */
void clearConsoleRow(int row)
{
    DWORD written;
    COORD rowStart;
    if (row < 0)
        return;
    rowStart.X = 0;
    rowStart.Y = (SHORT)row;
    FillConsoleOutputAttribute(consoleOutputHandle, consoleNormalAttribute, screenColumnCount, rowStart, &written);
    FillConsoleOutputCharacterA(consoleOutputHandle, ' ', screenColumnCount, rowStart, &written);
}

/* 清掉光标所在整行，并把光标放回原位置（供通用输入函数打印提示前调用） */
static void clearCurrentLine(void)
{
    CONSOLE_SCREEN_BUFFER_INFO bi;
    COORD pos;
    if (!GetConsoleScreenBufferInfo(consoleOutputHandle, &bi))
        return;
    pos = bi.dwCursorPosition;
    clearConsoleRow(pos.Y);
    moveCursorTo(pos.X, pos.Y);
}

/* 初始化控制台：编码、标题、缓冲区与窗口大小 */
void initializeConsoleWindow(void)
{
    SMALL_RECT r;
    COORD wsz;
    CONSOLE_SCREEN_BUFFER_INFO bi;
    consoleOutputHandle = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleOutputCP(936);
    SetConsoleTitleA("个人记账与消费分析系统 · 命令行版");
    SetConsoleCP(936);

    /* 第一步：先把缓冲区撑得足够大，保证当前窗口不会超出缓冲区 */
    wsz.X = 1000;
    wsz.Y = 1000;
    if (!SetConsoleScreenBufferSize(consoleOutputHandle, wsz))
    {
        consoleError("SetConsoleScreenBufferSize", GetLastError(), 1);
    }

    /* 第二步：设置目标窗口尺寸 */
    r.Left = 0;
    r.Top = 0;
    r.Right = SCREEN_WIDTH_CHARS - 1;
    r.Bottom = SCREEN_HEIGHT_CHARS - 1;
    if (!SetConsoleWindowInfo(consoleOutputHandle, TRUE, &r))
    {
        consoleError("SetConsoleWindowInfo", GetLastError(), 1);
    }

    /* 第三步：把缓冲区收缩到与窗口完全匹配，消除滚动条 */
    wsz.X = SCREEN_WIDTH_CHARS;
    wsz.Y = SCREEN_HEIGHT_CHARS;
    SetConsoleScreenBufferSize(consoleOutputHandle, wsz);
    if (GetConsoleScreenBufferInfo(consoleOutputHandle, &bi))
    {
        consoleNormalAttribute = bi.wAttributes;
        screenColumnCount = bi.srWindow.Right - bi.srWindow.Left + 1;
        screenRowCount = bi.srWindow.Bottom - bi.srWindow.Top + 1;
        if (screenColumnCount < 40)
            screenColumnCount = 40;
        if (screenRowCount < 10)
            screenRowCount = 10;
    }
}
/* 连续输出 count 个字符，用来画分隔线 */
void drawHorizontalLine(int n, char c)
{
    int i;
    for (i = 0; i < n; i++)
        putchar(c);
}

/* 用指定颜色输出一段文字，输出完自动恢复默认色 */
void printColoredText(const char *s, WORD c)
{
    setTextColor(c);
    printf("%s", s);
    restoreDefaultColor();
}

/* 按显示宽度左对齐输出一列 */
void printLeftAligned(const char *s, int w)
{
    char textBuffer[256];
    int d;
    fitStringToWidth(textBuffer, s, w);
    printf("%s", textBuffer);
    d = measureDisplayWidth(textBuffer);
    while (d < w)
    {
        putchar(' ');
        d++;
    }
}

/* 按显示宽度右对齐输出一列 */
void printRightAligned(const char *s, int w)
{
    char textBuffer[256];
    int d;
    fitStringToWidth(textBuffer, s, w);
    d = measureDisplayWidth(textBuffer);
    while (d < w)
    {
        putchar(' ');
        d++;
    }
    printf("%s", textBuffer);
}

/* 把工作目录切换到 exe 所在目录，保证 data、backup 路径固定 */
void changeWorkingDirToExeFolder(void)
{
    char p[MAX_PATH];
    char *s;
    DWORD n = GetModuleFileNameA(NULL, p, MAX_PATH);
    if (n == 0)
        return;
    s = strrchr(p, '\\');
    if (s)
    {
        *s = 0;
        SetCurrentDirectoryA(p);
    }
    else
    {
        consoleError("切换路径", GetLastError(), 1);
    }
}

/* =====================================================================
 *  三、交互输入：文本、金额、日期、是否确认
 * ===================================================================== */

/* 读一行键盘输入并去掉换行 */
void readInputLine(char *textBuffer, int capacity)
{
    if (!fgets(textBuffer, capacity, stdin))
    {
        textBuffer[0] = 0;
        return;
    }
    {
        int n = (int)strlen(textBuffer);
        if (n > 0 && textBuffer[n - 1] != '\n') // 清空缓冲区
        {
            int c;
            while ((c = getchar()) != '\n' && c != EOF)
            {
            }
        }
        while (n > 0 && (textBuffer[n - 1] == '\n' || textBuffer[n - 1] == '\r'))
            textBuffer[--n] = 0;
    }
}

/* =====================================================================
 *  二、页面骨架：标题条、分节标题、底部提示
 * ===================================================================== */

/* 页面开头第一行：清屏并画出顶部蓝色标题条 */
void beginPageFrame(const char *title)
{
    DWORD n;
    COORD p = {0, 0};
    const char *right = "余伟兵有限公司";

    clearScreen();
    // 上色
    FillConsoleOutputAttribute(consoleOutputHandle, BACKGROUND_BLUE | UI_STRONG, screenColumnCount, p, &n);
    FillConsoleOutputCharacterA(consoleOutputHandle, ' ', screenColumnCount, p, &n);
    moveCursorTo(2, 0);
    setTextColor(BACKGROUND_BLUE | UI_STRONG);
    printf("%s", title);
    moveCursorTo(screenColumnCount - measureDisplayWidth(right), 0);
    printf("%s", right);
    restoreDefaultColor();
    moveCursorTo(0, 1);
}

/* 页面结尾：画底部提示条，并把光标停到命令输入行 */
void drawFooterHint(const char *hint)
{
    /* 最后一行（SCREEN_HEIGHT_CHARS-1）在部分字体/窗口边框下会被裁掉半行，
       因此整个底部区上移一行，把输入行固定放在 SCREEN_HEIGHT_CHARS-2 */
    moveCursorTo(0, screenRowCount - 4);
    setTextColor(UI_WEAK);
    drawHorizontalLine(screenColumnCount - 1, '-');
    moveCursorTo(2, screenRowCount - 3);
    setTextColor(UI_WARN);
    printf("%s", hint);
    restoreDefaultColor();
    moveCursorTo(0, screenRowCount - 2);
}

/* =====================================================================
 *  三、交互输入：文本、金额、日期、是否确认
 * ===================================================================== */

/* 通用输入：显示标签与默认值，直接回车就采用默认值 */
void askTextField(const char *label, char *textBuffer, int capacity, const char *def)
{
    char tempText[512];
    clearCurrentLine();                                /* 修复：提示前清掉本行旧内容，避免文字重叠 */
    setTextColor(UI_MAIN);
    printf("  %s", label);
    restoreDefaultColor();
    if (def && def[0])
        printf(" [%s]", def);
    printf(": ");
    readInputLine(tempText, sizeof(tempText));
    if (tempText[0] == 0 && def)
        copyStringLimited(textBuffer, def, capacity);
    else
        copyStringLimited(textBuffer, tempText, capacity);
}

/* 询问一个金额 */
Money askMoneyValue(const char *label, Money def)
{
    char textBuffer[64], d[32];
    sprintf(d, "%.2f", def);
    askTextField(label, textBuffer, sizeof(textBuffer), d);
    return parseMoneyText(textBuffer);
}

/* 询问一个整数 */
int askIntegerValue(const char *label, int def)
{
    char textBuffer[64], d[16];
    sprintf(d, "%d", def);
    askTextField(label, textBuffer, sizeof(textBuffer), d);
    return atoi(textBuffer);
}

/* 询问日期，自动规范成 YYYY-MM-DD；
   修复：defaultDate 为默认日期（为空则用今天），输错日期会提示并重新输入 */
void askDateValue(const char *label, char *outputText, const char *defaultDate)
{
    char textBuffer[32];
    char today[12];
    char def[12];
    CONSOLE_SCREEN_BUFFER_INFO startInfo;
    COORD startPos;
    int hasStartPos = GetConsoleScreenBufferInfo(consoleOutputHandle, &startInfo);
    int firstTry = 1;
    if (hasStartPos)
        startPos = startInfo.dwCursorPosition;         /* 修复：记住提示起始位置，输错重问时回到原行 */
    if (defaultDate && defaultDate[0] && isValidDateText(defaultDate))
        copyStringLimited(def, defaultDate, 12); /* 修复：编辑旧账单时默认沿用原日期 */
    else
    {
        getTodayDateText(today);
        copyStringLimited(def, today, 12);
    }
    while (1)
    {
        if (!firstTry && hasStartPos)
            moveCursorTo(startPos.X, startPos.Y);
        firstTry = 0;
        askTextField(label, textBuffer, sizeof(textBuffer), def);
        if (textBuffer[0] == 0)
        {
            copyStringLimited(outputText, def, 12);
            return;
        }
        if (isValidDateText(textBuffer))
        {
            copyStringLimited(outputText, textBuffer, 12);
            return;
        }
        normalizeDateText(textBuffer, outputText);
        if (isValidDateText(outputText))
            return;
        /* 修复：输错日期不再静默改成今天，提示后重新输入 */
        showCenterToast("日期格式不对，例如 2026-12-01");
    }
}

/* 询问"确认吗"，输入 y 返回 1 */
int askYesNo(const char *msg)
{
    char textBuffer[16];
    clearCurrentLine();                                /* 修复：确认提示前清掉本行旧提示 */
    setTextColor(UI_WARN);
    printf("  %s (y/N): ", msg);
    restoreDefaultColor();
    readInputLine(textBuffer, sizeof(textBuffer));
    return (textBuffer[0] == 'y' || textBuffer[0] == 'Y');
}

/* =====================================================================
 *  二、页面骨架：标题条、分节标题、底部提示
 * ===================================================================== */

/* 画一条进度条或占比条，ratio 是 0 到 1 的比例 */
void drawProgressBar(int width, double ratio, WORD c)
{
    int i, n;
    if (ratio < 0)
        ratio = 0;
    n = (int)(ratio * width + 0.5);
    if (n > width)
        n = width;
    setTextColor(c);
    for (i = 0; i < n; i++)
        putchar('=');
    setTextColor(UI_WEAK);
    for (i = n; i < width; i++)
        putchar('-');
    restoreDefaultColor();
}

/* 在指定行画一节的小标题，并向右延伸一条横线 */
void drawSectionHeaderAt(int row, const char *t)
{
    moveCursorTo(2, row);
    setTextColor(BACKGROUND_BLUE | UI_STRONG);
    printf(" %s  ", t);
    restoreDefaultColor();
    setTextColor(UI_WEAK);
    {
        int w = 86 - measureDisplayWidth(t) - 4;
        if (w > 0)
            drawHorizontalLine(w, '-');
    }
    restoreDefaultColor();
    moveCursorTo(0, row + 1);
}

/* 在当前行画一节的小标题，画完光标自动到下一行 */
void drawSectionHeader(const char *t)
{
    CONSOLE_SCREEN_BUFFER_INFO bi;
    int y;
    GetConsoleScreenBufferInfo(consoleOutputHandle, &bi);
    y = bi.dwCursorPosition.Y;
    if (bi.dwCursorPosition.X > 0)
        y++; /* 当前行已写过内容，另起一行 */
    y++;
    moveCursorTo(2, y);
    setTextColor(BACKGROUND_BLUE | UI_STRONG);
    printf(" %s  ", t);
    restoreDefaultColor();
    setTextColor(UI_WEAK);
    {
        int w = 86 - measureDisplayWidth(t) - 4;
        if (w > 0)
            drawHorizontalLine(w, '-');
    }
    printf("\n");
    restoreDefaultColor();
}

/* =====================================================================
 *  一、控制台绘制的底层封装
 * ===================================================================== */

/* 取当前光标所在行号 */
int getCurrentCursorRow(void)
{
    CONSOLE_SCREEN_BUFFER_INFO bi;
    GetConsoleScreenBufferInfo(consoleOutputHandle, &bi);
    return bi.dwCursorPosition.Y;
}

/* =====================================================================
 *  二、页面骨架：标题条、分节标题、底部提示
 * ===================================================================== */

/* 在屏幕中部弹一条带底色的提示，例如"保存成功" */
void showCenterToast(const char *msg)
{
    int w = measureDisplayWidth(msg) + 6;
    int x = (screenColumnCount - w) / 2;
    int y = screenRowCount - 7;
    moveCursorTo(x, y);
    setTextColor(BACKGROUND_GREEN | UI_STRONG);
    {
        int i;
        for (i = 0; i < w; i++)
            printf(" ");
    }
    moveCursorTo(x + 3, y);
    printf("%s", msg);
    restoreDefaultColor();
    /* 停留一下再返回：否则调用方的 continue 会立刻 beginPageFrame 清屏，
       提示在几毫秒内被抹掉，用户根本看不到。注释掉本行即可恢复瞬时提示。 */
    Sleep(1000);
}

/* =====================================================================
 *  十四、页面：储蓄目标
 * ===================================================================== */

/* 页面：储蓄目标（进度条与剩余金额） */
void showSavingGoalPage(void)
{
    char cmd[64];
    for (;;)
    {
        int i;
        beginPageFrame("储蓄目标");
        moveCursorTo(2, 2);
        setTextColor(UI_WEAK);
        printf("给自己定个目标，看着进度条一点点变长");
        restoreDefaultColor();

        for (i = 0; i < savingGoalCount; i++)
        {
            SavingGoal *g = &allSavingGoals[i];
            char t1[40], t2[40], t3[40];
            double r = g->targetAmount > 0 ? g->savedAmount / g->targetAmount : 0;
            int row = 5 + i * 4;
            formatMoneyText(g->targetAmount, t1);
            formatMoneyText(g->savedAmount, t2);
            formatMoneyText(g->targetAmount - g->savedAmount, t3);
            moveCursorTo(2, row);
            setTextColor(UI_STRONG);
            printf("%d. %s", i + 1, g->name);
            restoreDefaultColor();
            setTextColor(UI_WEAK);
            printf("   截止 %s   已存 %d 笔", g->deadlineDate, g->depositCount);
            restoreDefaultColor();
            moveCursorTo(2, row + 1);
            printf("  ");
            drawProgressBar(60, r, r >= 1 ? UI_INCOME : UI_MAIN);
            printf("  %.1f%%\n", r * 100);
            moveCursorTo(2, row + 2);
            setTextColor(UI_WEAK);
            printf("  已存 ");
            restoreDefaultColor();
            setTextColor(UI_INCOME);
            printf("%s", t2);
            restoreDefaultColor();
            setTextColor(UI_WEAK);
            printf(" / %s    还差 ", t1);
            restoreDefaultColor();
            setTextColor(UI_EXPENSE);
            printf("%s\n", t3);
            restoreDefaultColor();
        }
        if (savingGoalCount == 0)
        {
            moveCursorTo(2, 6);
            setTextColor(UI_WEAK);
            printf("还没有储蓄目标，按 n 新建");
            restoreDefaultColor();
        }

        drawFooterHint("[n]新建 [s]存入一笔(从账户扣款) [d]销毁目标(钱退回账户) [q]返回");
        moveCursorTo(0, screenRowCount - 2);
        setTextColor(UI_MAIN);
        printf("命令> ");
        restoreDefaultColor();
        readInputLine(cmd, sizeof(cmd));

        if (cmd[0] == 'n')
        {
            char name[40];
            Money target;
            char dl[12];
            if (savingGoalCount >= MAX_SAVING_GOAL_COUNT)
            {
                showCenterToast("目标数量已达上限");
                continue;
            }
            clearConsoleRow(screenRowCount - 2);       /* 修复：清掉"命令> n"再打印提示，避免残留旧字 */
            moveCursorTo(0, screenRowCount - 2);
            printf("  目标名称（如：旅游基金）: ");
            readInputLine(name, sizeof(name));
            if (!name[0])
                continue;
            target = askMoneyValue("目标金额", 0);
            if (target <= 0)
                continue;
            askDateValue("截止日期", dl, NULL); /* 修复：新增参数，NULL 表示默认今天 */
            {
                SavingGoal *g = &allSavingGoals[savingGoalCount++];
                memset(g, 0, sizeof(SavingGoal));
                g->id = nextGoalId++;
                copyStringLimited(g->name, name, 32);
                g->targetAmount = target;
                copyStringLimited(g->deadlineDate, dl, 12);
                g->isGoalActive = 1;
                saveAllDataToFile();
            }
        }
        else if (cmd[0] == 's')
        {
            int k = askIntegerValue("第几个目标 (0 取消)", 0);
            if (k >= 1 && k <= savingGoalCount)
            {
                int depositAccountId;
                Money depositAmount;
                char depositDateText[12];
                /* 钱必须从某个账户里扣出来，所以先让用户挑账户 */
                depositAccountId = chooseAccountByList("从哪个账户扣款", 0);
                if (depositAccountId == 0)
                    continue; /* 还没有账户，或用户取消了 */
                depositAmount = askMoneyValue("存入金额", 0);
                if (depositAmount > 0)
                {
                    getTodayDateText(depositDateText);
                    if (depositIntoSavingGoal(k - 1, depositAccountId, depositAmount, depositDateText))
                    {
                        saveAllDataToFile();
                        autoBackupIfDataChanged();
                        showCenterToast("已存入，账户余额已扣减");
                    }
                    else
                    {
                        showCenterToast("存入失败：余额不足或存入笔数已满");
                    }
                }
            }
        }
        else if (cmd[0] == 'd')
        {
            int k = askIntegerValue("要销毁第几个 (0 取消)", 0);
            if (k >= 1 && k <= savingGoalCount)
            {
                char confirmText[120];
                char savedAmountText[40];
                formatMoneyText(allSavingGoals[k - 1].savedAmount, savedAmountText);
                snprintf(confirmText, sizeof(confirmText),
                         "销毁后已锁住的 %s 元会退回原账户，确定销毁？", savedAmountText);
                if (askYesNo(confirmText))
                {
                    /* 存入明细跟着目标一起删掉，账户余额是现算的，钱就自动回来了 */
                    removeSavingGoalAt(k - 1);
                    saveAllDataToFile();
                    autoBackupIfDataChanged();
                    showCenterToast("目标已销毁，钱已退回原账户");
                }
            }
        }
        else if (cmd[0] == 'q')
            return;
    }
}

/* =====================================================================
 *  十六、主菜单
 * ===================================================================== */

/* 主菜单：功能导航、本月摘要、最近流水、账户余额、支出 Top3 */
void showMainMenuPage(void)
{
    char textBuffer[64];

    beginPageFrame("个人记账与消费分析系统");

    /* 顶栏：时间、记录数、账户数、当前用户 */
    moveCursorTo(2, 2);
    setTextColor(UI_WEAK);
    {
        time_t t = time(NULL);
        struct tm *lt = localtime(&t);
        sprintf(textBuffer, "%04d-%02d-%02d %02d:%02d", lt->tm_year + 1900, lt->tm_mon + 1,
                lt->tm_mday, lt->tm_hour, lt->tm_min);
    }
    printf("%s   共 %d 笔记录   %d 个账户", textBuffer, billRecordCount, accountRecordCount);
    restoreDefaultColor();
    if (currentUserIndex >= 0 && currentUserIndex < userAccountCount)
    {
        moveCursorTo(74, 2);
        setTextColor(UI_WEAK);
        printf("当前用户 ");
        restoreDefaultColor();
        setTextColor(UI_STRONG);
        printf("%s", allUserAccounts[currentUserIndex].userName);
        restoreDefaultColor();
    }

    /* 首页只保留功能导航：收支摘要、最近流水、账户余额、Top3 都去掉了 */
    moveCursorTo(4, 6);
    setTextColor(UI_WEAK);
    printf("功能导航");
    restoreDefaultColor();

    {
        static const char *items[12] = {
            "概览（本月收支 + 健康分）", "记一笔（手工 / 模板）", "流水明细（查改删 + 筛选）",
            "账户与转账", "统计分析（饼图 + 柱状图）", "预算管理（80% 预警）",
            "年度报告（趋势 + Top5）", "记账模板（一键入账）", "周期账单（按天自动补账）",
            "储蓄目标（进度条）", "数据中心（导入导出/备份）", "退出"};
        static const char keys[12] = {'1', '2', '3', '4', '5', '6', '7', '8', '9', 'a', 'b', '0'};
        int k;
        for (k = 0; k < 12; k++)
        {
            int col = k / 6;
            int row = 8 + (k % 6) * 2;
            moveCursorTo(4 + col * 46, row);
            setTextColor(UI_MAIN);
            printf("[%c]", keys[k]);
            restoreDefaultColor();
            printf(" %s", items[k]);
        }
    }

    /* 一个账户都没有时给一句引导：账户现在由用户自己创建 */
    if (accountRecordCount == 0)
    {
        moveCursorTo(4, 22);
        setTextColor(UI_WARN);
        printf("还没有账户：按 4 进入【账户与转账】创建第一个账户，之后才能记账");
        restoreDefaultColor();
    }

    drawFooterHint("请输入功能编号（c 切换用户），回车确认");
    moveCursorTo(0, screenRowCount - 2);
    setTextColor(UI_MAIN);
    printf("选择 > ");
    restoreDefaultColor();
}

/* =====================================================================
 *  页面：用户登录 / 注册 / 注销
 *      每个用户一个独立数据目录；密码明文保存，方便忘记时查看。
 *      返回登录成功的用户下标；用户选择退出程序时返回 -1。
 * ===================================================================== */

/* 提问前先把底部输入行清空，避免连续提问时文字叠在一起 */
static void clearInputRow(void)
{
    clearConsoleRow(screenRowCount - 2);               /* 修复：复用统一的整行清空函数 */
    moveCursorTo(0, screenRowCount - 2);
}

/* 在底部输入行问一行文字 */
static void askOnInputRow(const char *label, char *textBuffer, int capacity)
{
    clearInputRow();
    setTextColor(UI_MAIN);
    printf("  %s: ", label);
    restoreDefaultColor();
    readInputLine(textBuffer, capacity);
}

/* 页面：登录、注册新用户、注销账号 */
int showLoginPage(void)
{
    char command[64];
    while (1)
    {
        int i;
        beginPageFrame("用户登录-小程序大师作-请支持正版");

        moveCursorTo(2, 2);
        setTextColor(UI_WEAK);
        printf("每个用户免费享有独立的数据目录,账本互不干扰;");
        restoreDefaultColor();

        drawSectionHeaderAt(4, "已有用户");
        for (i = 0; i < userAccountCount; i++)
        {
            moveCursorTo(4, 6 + i);
            setTextColor(UI_MAIN);
            printf("[%d]", i + 1);
            restoreDefaultColor();
            printLeftAligned(allUserAccounts[i].userName, 20);
            setTextColor(UI_WEAK);
            printf("注册于 %s", allUserAccounts[i].registerDate);
            restoreDefaultColor();
        }
        if (userAccountCount == 0)
        {
            moveCursorTo(4, 6);
            setTextColor(UI_WEAK);
            printf("还没有任何用户，按 n 注册第一个账号");
            restoreDefaultColor();
        }

        drawFooterHint("[序号]登录  [n]注册新用户  [x]注销账号  [q]退出程序");
        moveCursorTo(0, screenRowCount - 2);
        setTextColor(UI_MAIN);
        printf("命令> ");
        restoreDefaultColor();
        readInputLine(command, sizeof(command));

        if (command[0] == 'q' || command[0] == 'Q')
        {
            return -1;
        }
        else if (command[0] == 'n' || command[0] == 'N')
        {
            /* 注册：用户名不能为空、不能重名、不能带竖线（竖线是存档里的分隔符） */
            char userName[USER_NAME_MAX_LEN], password[USER_PASSWORD_MAX_LEN];
            char passwordAgain[USER_PASSWORD_MAX_LEN];
            int newUserIndex;
            askOnInputRow("新用户名（不能带 | 符号）", userName, sizeof(userName));
            if (!userName[0])
            {
                showCenterToast("用户名不能为空");
                continue;
            }
            if (findUserIndexByName(userName) >= 0)
            {
                showCenterToast("这个用户名已经被注册");
                continue;
            }
            askOnInputRow("密码:", password, sizeof(password));
            if (!password[0])
            {
                showCenterToast("密码不能为空");
                continue;
            }
            askOnInputRow("再输一遍密码", passwordAgain, sizeof(passwordAgain));
            if (strcmp(password, passwordAgain))
            {
                showCenterToast("两次输入的密码不一致");
                continue;
            }
            newUserIndex = registerUserAccount(userName, password);
            if (newUserIndex < 0)
            {
                showCenterToast("注册失败：名字太长或带了 | 符号");
                continue;
            }
            showCenterToast("注册成功");
            return newUserIndex;
        }
        else if (command[0] == 'x' || command[0] == 'X')
        {
            /* 注销：先验密码，再看这个用户的钱是否都清零了 */
            int k = askIntegerValue("要注销第几个用户 (0 取消)", 0);
            if (k >= 1 && k <= userAccountCount)
            {
                char password[USER_PASSWORD_MAX_LEN];
                char reasonText[200];
                askOnInputRow("这个用户的密码:", password, sizeof(password));
                if (!verifyUserPassword(k - 1, password))
                {
                    showCenterToast("密码不正确!");
                    continue;
                }
                /* 判断"有没有钱"要看数据，所以先把它的账本读进来 */
                switchToUserDataFolder(k - 1);
                loadAllDataFromFile();
                if (!canDeleteCurrentUser(reasonText, sizeof(reasonText)))
                {
                    showCenterToast("还不能注销");
                    clearInputRow();
                    setTextColor(UI_EXPENSE);
                    printf("  %s", reasonText);
                    restoreDefaultColor();
                    /* 修复：提示改到下一行显示，原来同一行又回到第 0 列打印"按回车继续..."，
                       会把原因文字开头的"账户[人民币现"覆盖掉，只剩"金]还有余额..." */
                    clearConsoleRow(screenRowCount - 1);   /* 修复：先清掉上一行提问残留的旧字，再显示提示 */
                    moveCursorTo(2, screenRowCount - 1);
                    printf("按回车继续...");
                    readInputLine(command, sizeof(command));
                    continue;
                }
                if (askYesNo("确认注销？数据目录会改名归档保留，不会直接删除"))
                {
                    deleteUserAccount(k - 1);
                    showCenterToast("已注销，数据已归档");
                }
            }
        }
        else if (command[0] >= '1' && command[0] <= '9')
        {
            int k = atoi(command); /* 支持两位数，比如第 12 个用户就输 12 */
            if (k >= 1 && k <= userAccountCount)
            {
                char password[USER_PASSWORD_MAX_LEN];
                askOnInputRow("这个用户的密码（明文显示）", password, sizeof(password));
                if (verifyUserPassword(k - 1, password))
                    return k - 1;
                showCenterToast("密码不正确");
            }
        }
    }
}
