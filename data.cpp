/* =====================================================================
 *  data.cpp  ——  data 模块：导入导出、备份回滚与年度报告
 *  ---------------------------------------------------------------------
 *  负责人：成员 C
 *  职责  ：多用户（用户名单、注册登录、切换数据目录、注销）、纯文本数据读写、
 *          CSV 导入导出（容错与重复检测）、备份回滚、
 *          年度报告的数据汇总，以及"数据中心 / 年度报告"两个页面。
 *  依赖  ：common.h（类型与工具）、core.h、stat.h（年度报告要借用汇总函数）
 * ===================================================================== */

/* 四个模块的头文件统一包含：页面会跨模块调用，写全避免漏声明 */
#include "common.h"
#include "core.h"
#include "stat.h"
#include "data.h"
#include "ui.h"

/* =====================================================================
 *  零、多用户：用户名单、注册登录、切换数据目录、注销
 *      每个用户一个数据目录（data/用户名/），账本互不干扰；
 *      密码按要求明文保存在 data/users.txt，忘记时可以直接打开看。
 * ===================================================================== */

/* 全局定义：用户名单、当前登录用户、当前用户的三个路径 */
UserAccount allUserAccounts[MAX_USER_ACCOUNT_COUNT];
int userAccountCount = 0;
int currentUserIndex = -1; /* -1 表示还没登录 */
char activeUserFolder[PATH_TEXT_MAX_LEN] = "";
char activeDataFilePath[PATH_TEXT_MAX_LEN] = "";
char activeBackupFolder[PATH_TEXT_MAX_LEN] = "";

/* 修复：存档字段用 | 分隔，字段里出现 | 或 \ 时加反斜杠转义，避免整行错位；
   读取时由 common.h 里的 splitDelimitedLine 还原 */
static void escapeArchiveField(const char *in, char *out, int capacity)
{
    int i, k = 0;
    if (!in)
        in = "";
    for (i = 0; in[i] && k < capacity - 2; i++)
    {
        if (in[i] == '|' || in[i] == '\\')
            out[k++] = '\\';
        out[k++] = in[i];
    }
    out[k] = 0;
}

/* 把用户名里不能当文件夹名的字符换成下划线 */
static void makeSafeFolderName(const char *userName, char *folderName, int capacity)
{
    int i;
    copyStringLimited(folderName, userName, capacity);
    for (i = 0; folderName[i]; i++)
    {
        char c = folderName[i];
        if (c == '\\' || c == '/' || c == ':' || c == '*' || c == '?' || c == '"' ||
            c == '<' || c == '>' || c == '|' || c == ' ')
            folderName[i] = '_';
    }
    if (folderName[0] == '.')
        folderName[0] = '_'; /* 不让目录变成隐藏目录 */
    if (!folderName[0])
        copyStringLimited(folderName, "user", capacity);
}

/* 读入用户名单 data/users.txt；没有这个文件就当作一个用户都没有 */
void loadUserListFromFile(void)
{
    FILE *f;
    char line[512];
    char *fld[8];
    userAccountCount = 0;
    currentUserIndex = -1;
    if (!(f = fopen(USER_LIST_FILE_PATH, "rb")))
        return;
    while (fgets(line, sizeof(line), f))
    {
        char *p = trimWhitespace(line);
        UserAccount *u;
        if (*p == 0 || *p == '#') // 跳过#FINANCE v1
            continue;
        int n = splitDelimitedLine(p, fld, 8);
        if (n < 4 || userAccountCount >= MAX_USER_ACCOUNT_COUNT)//跳过非法行
            continue;
        u = &allUserAccounts[userAccountCount++];//成功读取
        memset(u, 0, sizeof(UserAccount));
        copyStringLimited(u->userName, fld[0], USER_NAME_MAX_LEN);
        copyStringLimited(u->password, fld[1], USER_PASSWORD_MAX_LEN);
        copyStringLimited(u->registerDate, fld[2], 12);
        copyStringLimited(u->folderName, fld[3], USER_FOLDER_MAX_LEN);
    }
    fclose(f);
}

/* 把用户名单写回 data/users.txt（先写临时文件再改名，防止写坏） */
void saveUserListToFile(void)
{
    FILE *f;
    int i;
    if (!(f = fopen("data/users.txt.tempText", "wb")))
        return;
    fprintf(f, "#USERS v1  格式：用户名|密码(明文)|注册日期|数据目录名\n");
    for (i = 0; i < userAccountCount; i++)
    {
        char eUserName[USER_NAME_MAX_LEN * 2 + 2];
        char ePassword[USER_PASSWORD_MAX_LEN * 2 + 2];
        escapeArchiveField(allUserAccounts[i].userName, eUserName, sizeof(eUserName));   /* 修复：转义存档分隔符 */
        escapeArchiveField(allUserAccounts[i].password, ePassword, sizeof(ePassword));   /* 修复：转义存档分隔符 */
        fprintf(f, "%s|%s|%s|%s\n",
                eUserName, ePassword,
                allUserAccounts[i].registerDate, allUserAccounts[i].folderName);
    }
    fclose(f);
    remove(USER_LIST_FILE_PATH);
    rename("data/users.txt.tempText", USER_LIST_FILE_PATH);
}

/* 按用户名查是第几个用户，找不到返回 -1 */
int findUserIndexByName(const char *userName)
{
    int i;
    if (!userName)
        return -1;
    for (i = 0; i < userAccountCount; i++)
        if (!strcmp(allUserAccounts[i].userName, userName))
            return i;
    return -1;
}

/* 注册新用户：名字为空、重名、太长、带竖线（会和存档分隔符冲突）都失败。
   成功返回新用户的下标，失败返回 -1 */
int registerUserAccount(const char *userName, const char *password)
{
    UserAccount *u;
    char baseFolder[USER_FOLDER_MAX_LEN], folderName[USER_FOLDER_MAX_LEN];
    int i, suffix;

    if (!userName || !userName[0] || !password || !password[0])
        return -1;
    if (strlen(userName) >= USER_NAME_MAX_LEN)
        return -1;
    if (strlen(password) >= USER_PASSWORD_MAX_LEN)
        return -1;
    if (strchr(userName, '|') || strchr(password, '|'))
        return -1;
    if (userAccountCount >= MAX_USER_ACCOUNT_COUNT)
        return -1;
    if (findUserIndexByName(userName) >= 0)
        return -1;

    /* 目录名撞车（比如两个用户名清洗后一样）就加序号 */
    makeSafeFolderName(userName, baseFolder, USER_FOLDER_MAX_LEN);
    copyStringLimited(folderName, baseFolder, USER_FOLDER_MAX_LEN);
    for (suffix = 2;; suffix++)
    {
        int used = 0;
        for (i = 0; i < userAccountCount; i++)
            if (!strcmp(allUserAccounts[i].folderName, folderName))
            {
                used = 1;
                break;
            }
        if (!used)
            break;
        snprintf(folderName, sizeof(folderName), "%s_%d", baseFolder, suffix);
    }

    u = &allUserAccounts[userAccountCount];
    memset(u, 0, sizeof(UserAccount));
    copyStringLimited(u->userName, userName, USER_NAME_MAX_LEN);
    copyStringLimited(u->password, password, USER_PASSWORD_MAX_LEN);
    getTodayDateText(u->registerDate);
    copyStringLimited(u->folderName, folderName, USER_FOLDER_MAX_LEN);
    userAccountCount++;
    saveUserListToFile();
    return userAccountCount - 1;
}

/* 校验密码，一致返回 1 */
int verifyUserPassword(int userIndex, const char *password)
{
    if (userIndex < 0 || userIndex >= userAccountCount || !password)
        return 0;
    return !strcmp(allUserAccounts[userIndex].password, password);
}

/* 把"当前用户"切到指定用户：拼出这个用户的数据文件与备份目录，并建好目录
activeUserFolderdata/张三打开数据目录、CSV 导出
activeDataFilePathdata/张三/finance.db读档、存盘、临时文件
activeBackupFolderdata/张三/backup自动备份、回滚列表 */
void switchToUserDataFolder(int userIndex)
{
    if (userIndex < 0 || userIndex >= userAccountCount)
        return;
    currentUserIndex = userIndex;
    snprintf(activeUserFolder, sizeof(activeUserFolder), "%s/%s",
             USER_DATA_ROOT, allUserAccounts[userIndex].folderName);
    snprintf(activeDataFilePath, sizeof(activeDataFilePath), "%s/finance.db", activeUserFolder);
    snprintf(activeBackupFolder, sizeof(activeBackupFolder), "%s/backup", activeUserFolder);
    _mkdir(USER_DATA_ROOT);
    _mkdir(activeUserFolder);
    _mkdir(activeBackupFolder);
}

/* 能不能注销：规定"所有账户都没钱"才行，另外储蓄目标里也不能还锁着钱。
   不满足时把原因写进 reasonText，返回 0 */
int canDeleteCurrentUser(char *reasonText, int capacity)
{
    int i;
    Money lockedAmount = computeTotalLockedAmount();
    if (reasonText && capacity > 0)
        reasonText[0] = 0;

    if (lockedAmount > 0.005)
    {
        if (reasonText)
            snprintf(reasonText, capacity,
                     "储蓄目标里还锁着 %.2f,请先销毁目标把钱取回", lockedAmount);
        return 0;
    }
    for (i = 0; i < accountRecordCount; i++)
    {
        Money balance = computeAccountBalance(allAccountRecords[i].id);
        if (balance > 0.005 || balance < -0.005)
        {
            char amountText[40];
            formatMoneyText(balance, amountText);
            if (reasonText)
                snprintf(reasonText, capacity,
                         "账户[%s]还有余额 %s,注销前必须先清零",
                         allAccountRecords[i].name, amountText);
            return 0;
        }
    }
    return 1;
}

/* 注销指定用户：把它的数据目录改名归档（不直接删，防止手滑），再从名单里去掉。
   成功返回 1 */
int deleteUserAccount(int userIndex)
{
    char userFolder[PATH_TEXT_MAX_LEN];
    char archiveFolder[PATH_TEXT_MAX_LEN];
    char timeText[32];
    int j;
    time_t t;
    struct tm *lt;

    if (userIndex < 0 || userIndex >= userAccountCount)
        return 0;

    t = time(NULL);
    lt = localtime(&t);
    strftime(timeText, sizeof(timeText), "%Y%m%d_%H%M%S", lt);
    snprintf(userFolder, sizeof(userFolder), "%s/%s", USER_DATA_ROOT, allUserAccounts[userIndex].folderName);
    snprintf(archiveFolder, sizeof(archiveFolder), "%s/_已注销_%s_%s",
             USER_DATA_ROOT, allUserAccounts[userIndex].folderName, timeText);
    rename(userFolder, archiveFolder); /* 目录还不存在时失败也无妨 */

    for (j = userIndex; j < userAccountCount - 1; j++)
        allUserAccounts[j] = allUserAccounts[j + 1];
    userAccountCount--;
    if (currentUserIndex == userIndex)
        currentUserIndex = -1;
    else if (currentUserIndex > userIndex)
        currentUserIndex--;
    saveUserListToFile();
    return 1;
}

/* 当前用户导出 CSV 的路径：放在自己的数据目录里，文件名带上用户名和导出时间，
   这样导出多次也不会互相覆盖 */
static void buildExportCsvPath(char *outputText, int capacity)
{
    char timeText[32];
    time_t now = time(NULL);
    struct tm *local = localtime(&now);
    strftime(timeText, sizeof(timeText), "%Y%m%d_%H%M%S", local);
    snprintf(outputText, capacity, "%s/export_%s_%s.csv",
             activeUserFolder,
             currentUserIndex >= 0 ? allUserAccounts[currentUserIndex].folderName : "user",
             timeText);
}

/* 把相对路径换成绝对路径，方便用户直接去文件夹里找 */
static void getAbsolutePathText(const char *pathText, char *outputText, int capacity)
{
    char fullPath[1024];
    if (_fullpath(fullPath, pathText, sizeof(fullPath)))
        copyStringLimited(outputText, fullPath, capacity);
    else
        copyStringLimited(outputText, pathText, capacity);
}

/* 在页面上报告"文件已经写到哪里"，并停下来等用户看完 */
static void showFileResultOnPage(const char *titleText, const char *filePath)
{
    char fullPath[PATH_TEXT_MAX_LEN];
    getAbsolutePathText(filePath, fullPath, sizeof(fullPath));
    showCenterToast(titleText);
    clearConsoleRow(screenRowCount - 7);               /* 修复：清掉提示条/旧页面内容，避免和结果文字重叠 */
    moveCursorTo(2, screenRowCount - 7);
    setTextColor(UI_STRONG);
    printf("%s：%s", titleText, fullPath);
    restoreDefaultColor();
    clearConsoleRow(screenRowCount - 2);               /* 修复：清掉原命令提示残留，再显示按回车提示 */
    moveCursorTo(0, screenRowCount - 2);
    printf("  按回车继续...");
    {
        char textBuffer[64];
        readInputLine(textBuffer, sizeof(textBuffer));
    }
}

/* =====================================================================
 *  一、本地持久化（纯文本 data/finance.db）
 * ===================================================================== */

/* 把内存里全部数据写回 data/finance.db */
void saveAllDataToFile(void)
{
    FILE *f;
    int i, j;
    char tempFilePath[PATH_TEXT_MAX_LEN + 16];
    if (!activeDataFilePath[0])
        return; /* 还没登录，无处可写 */
    snprintf(tempFilePath, sizeof(tempFilePath), "%s.tempText", activeDataFilePath);
    if (!(f = fopen(tempFilePath, "wb")))
        return;

    fprintf(f, "#FINANCE v1\n");
    fprintf(f, "[NEXTID]\n%d|%d|%d|%d|%d\n", nextAccountId, nextBillId, nextTemplateId, nextRecurringId, nextGoalId);

    fprintf(f, "[ACCOUNT]\n");
    for (i = 0; i < accountRecordCount; i++)
    {
        char eName[64];                                  /* 修复：账户名转义 */
        escapeArchiveField(allAccountRecords[i].name, eName, sizeof(eName));
        fprintf(f, "%d|%s|%d|%.2f\n", allAccountRecords[i].id, eName, allAccountRecords[i].type, allAccountRecords[i].initialBalance);
    }

    fprintf(f, "[BILL]\n");
    for (i = 0; i < billRecordCount; i++)
    {
        BillRecord *b = &allBillRecords[i];
        char ePrimary[64], eSecondary[64], eNote[160], eTag[144];   /* 修复：分类/备注/标签转义 */
        escapeArchiveField(b->primaryCategory, ePrimary, sizeof(ePrimary));
        escapeArchiveField(b->secondaryCategory, eSecondary, sizeof(eSecondary));
        escapeArchiveField(b->noteText, eNote, sizeof(eNote));
        escapeArchiveField(b->tagText, eTag, sizeof(eTag));
        fprintf(f, "%d|%d|%.2f|%s|%s|%d|%d|%.2f|%s|%s|%s|%d\n",
                b->id, b->type, b->amount, ePrimary, eSecondary, b->accountId, b->targetAccountId,
                b->transferFee, b->billDate, eNote, eTag, b->recurringRuleId);
    }

    fprintf(f, "[TEMPLATE]\n");
    for (i = 0; i < templateCount; i++)
    {
        QuickTemplate *t = &allTemplates[i];
        char eName[80], ePrimary[64], eSecondary[64], eNote[160];   /* 修复：模板文字字段转义 */
        escapeArchiveField(t->name, eName, sizeof(eName));
        escapeArchiveField(t->primaryCategory, ePrimary, sizeof(ePrimary));
        escapeArchiveField(t->secondaryCategory, eSecondary, sizeof(eSecondary));
        escapeArchiveField(t->noteText, eNote, sizeof(eNote));
        fprintf(f, "%d|%s|%d|%.2f|%s|%s|%d|%s|%d\n",
                t->id, eName, t->type, t->amount, ePrimary, eSecondary, t->accountId, eNote, t->isTemplateEnabled);
    }

    fprintf(f, "[RECUR]\n");
    for (i = 0; i < recurringRuleCount; i++)
    {
        RecurringRule *r = &allRecurringRules[i];
        char eName[80], ePrimary[64], eSecondary[64];   /* 修复：周期规则文字字段转义 */
        escapeArchiveField(r->name, eName, sizeof(eName));
        escapeArchiveField(r->primaryCategory, ePrimary, sizeof(ePrimary));
        escapeArchiveField(r->secondaryCategory, eSecondary, sizeof(eSecondary));
        fprintf(f, "%d|%s|%.2f|%s|%s|%d|%d|%d|%s\n",
                r->id, eName, r->amount, ePrimary, eSecondary, r->accountId,
                r->intervalDays, r->enabled, r->lastGeneratedDate);
    }

    fprintf(f, "[GOAL]\n");
    for (i = 0; i < savingGoalCount; i++)
    {
        SavingGoal *g = &allSavingGoals[i];
        char eName[80];                                  /* 修复：储蓄目标名转义 */
        escapeArchiveField(g->name, eName, sizeof(eName));
        fprintf(f, "%d|%s|%.2f|%.2f|%s|%d\n",
                g->id, eName, g->targetAmount, g->savedAmount, g->deadlineDate, g->isGoalActive);
    }

    /* 存入明细单独成段：一行一笔，记清楚钱是从哪个账户扣的，销毁目标时才知道退给谁 */
    fprintf(f, "[GOALDEPOSIT]\n");
    for (i = 0; i < savingGoalCount; i++)
    {
        SavingGoal *g = &allSavingGoals[i];
        for (j = 0; j < g->depositCount; j++)
            fprintf(f, "%d|%d|%.2f|%s\n",
                    g->id, g->deposits[j].depositAccountId, g->deposits[j].depositAmount, g->deposits[j].depositDate);
    }

    fprintf(f, "[BUDGET]\n");
    for (i = 0; i < monthlyBudgetCount; i++)
    {
        MonthlyBudget *b = &allMonthlyBudgets[i];
        fprintf(f, "%s|%.2f|", b->month, b->totalBudgetAmount);
        for (j = 0; j < b->categoryBudgetCount; j++)
            fprintf(f, "%s%s:%.2f", j ? "," : "", b->primaryCategory[j], b->categoryAmounts[j]);
        fprintf(f, "\n");
    }
    fclose(f);
    remove(activeDataFilePath);
    rename(tempFilePath, activeDataFilePath);
}

/* 启动时从 data/finance.db 读入全部数据 */
void loadAllDataFromFile(void)
{
    FILE *f;
    char line[1024];
    char *fld[20];
    int sect = 0;
    //切换数据，因此要清空状态
    accountRecordCount = billRecordCount = templateCount = recurringRuleCount = savingGoalCount = monthlyBudgetCount = 0;

    if (!activeDataFilePath[0])
        return; /* 还没登录，无处可读 */
    if (!(f = fopen(activeDataFilePath, "rb")))
        return;

    while (fgets(line, sizeof(line), f))
    {
        char *p = trimWhitespace(line);
        if (*p == 0 || *p == '#')
            continue;

        if (*p == '[')
        {
            if (strstr(p, "ACCOUNT"))
                sect = 1;
            else if (strstr(p, "BILL"))
                sect = 2;
            else if (strstr(p, "TEMPLATE"))
                sect = 3;
            else if (strstr(p, "RECUR"))
                sect = 4;
            else if (strstr(p, "GOALDEPOSIT"))
                sect = 8;
            else if (strstr(p, "GOAL"))
                sect = 5;
            else if (strstr(p, "BUDGET"))
                sect = 6;
            else if (strstr(p, "NEXTID"))
                sect = 7;
            else
                sect = 0;
            continue;
        }

        if (sect == 7)
        {
            sscanf(p, "%d|%d|%d|%d|%d", &nextAccountId, &nextBillId, &nextTemplateId, &nextRecurringId, &nextGoalId);
            sect = 0;
            continue;
        }
        if (sect == 1)//账户
        {
            memset(&allAccountRecords[accountRecordCount], 0, sizeof(AccountRecord));
            int n = splitDelimitedLine(p, fld, 8);
            if (n < 4 || accountRecordCount >= MAX_ACCOUNT_COUNT)
                continue;
            allAccountRecords[accountRecordCount].id = atoi(fld[0]);
            copyStringLimited(allAccountRecords[accountRecordCount].name, fld[1], 24);
            allAccountRecords[accountRecordCount].type = atoi(fld[2]);
            allAccountRecords[accountRecordCount].initialBalance = atof(fld[3]);
            accountRecordCount++;
        }
        else if (sect == 2)
        {
            int n = splitDelimitedLine(p, fld, 16);
            BillRecord *b;
            if (n < 12 || billRecordCount >= MAX_BILL_RECORD_COUNT)
                continue;
            b = &allBillRecords[billRecordCount];
            memset(b, 0, sizeof(BillRecord));
            b->id = atoi(fld[0]);
            b->type = atoi(fld[1]);
            b->amount = atof(fld[2]);
            copyStringLimited(b->primaryCategory, fld[3], 24);
            copyStringLimited(b->secondaryCategory, fld[4], 24);
            b->accountId = atoi(fld[5]);
            b->targetAccountId = atoi(fld[6]);
            b->transferFee = atof(fld[7]);
            copyStringLimited(b->billDate, fld[8], 12);
            copyStringLimited(b->noteText, fld[9], 72);
            copyStringLimited(b->tagText, fld[10], 64);
            b->recurringRuleId = atoi(fld[11]);
            billRecordCount++;
        }
        else if (sect == 3)
        {
            int n = splitDelimitedLine(p, fld, 12);
            QuickTemplate *t;
            if (n < 8 || templateCount >= MAX_TEMPLATE_COUNT)
                continue;
            t = &allTemplates[templateCount];
            memset(t, 0, sizeof(QuickTemplate));
            t->id = atoi(fld[0]);
            copyStringLimited(t->name, fld[1], 32);
            t->type = atoi(fld[2]);
            t->amount = atof(fld[3]);
            copyStringLimited(t->primaryCategory, fld[4], 24);
            copyStringLimited(t->secondaryCategory, fld[5], 24);
            t->accountId = atoi(fld[6]);
            copyStringLimited(t->noteText, fld[7], 72);
            t->isTemplateEnabled = n > 8 ? atoi(fld[8]) : 0;
            templateCount++;
        }
        else if (sect == 4)
        {
            int n = splitDelimitedLine(p, fld, 12);
            RecurringRule *r;
            if (n < 9 || recurringRuleCount >= MAX_RECURRING_COUNT)
                continue;
            r = &allRecurringRules[recurringRuleCount];
            memset(r, 0, sizeof(RecurringRule));
            r->id = atoi(fld[0]);
            copyStringLimited(r->name, fld[1], 32);
            r->amount = atof(fld[2]);
            copyStringLimited(r->primaryCategory, fld[3], 24);
            copyStringLimited(r->secondaryCategory, fld[4], 24);
            r->accountId = atoi(fld[5]);
            r->intervalDays = atoi(fld[6]); /* 周期：每多少天入账一次 */
            if (r->intervalDays < 1)
                r->intervalDays = 30;
            r->enabled = atoi(fld[7]);
            copyStringLimited(r->lastGeneratedDate, fld[8], 12);
            /* 兼容旧存档：这一栏以前存的是"YYYY-MM"，补成"YYYY-MM-01" */
            if (strlen(r->lastGeneratedDate) == 7)
            {
                char fullDate[12];
                snprintf(fullDate, sizeof(fullDate), "%s-01", r->lastGeneratedDate);
                copyStringLimited(r->lastGeneratedDate, fullDate, 12);
            }
            recurringRuleCount++;
        }
        else if (sect == 5)
        {
            int n = splitDelimitedLine(p, fld, 8);
            SavingGoal *g;
            if (n < 6 || savingGoalCount >= MAX_SAVING_GOAL_COUNT)
                continue;
            g = &allSavingGoals[savingGoalCount];
            memset(g, 0, sizeof(SavingGoal));
            g->id = atoi(fld[0]);
            copyStringLimited(g->name, fld[1], 32);
            g->targetAmount = atof(fld[2]);
            g->savedAmount = atof(fld[3]);
            copyStringLimited(g->deadlineDate, fld[4], 12);
            g->isGoalActive = atoi(fld[5]);
            savingGoalCount++;
        }
        else if (sect == 8)
        {
            int n = splitDelimitedLine(p, fld, 8);
            int goalId, goalIndex = -1, k;
            SavingGoal *g;
            if (n < 4)
                continue;
            goalId = atoi(fld[0]);
            for (k = 0; k < savingGoalCount; k++)
                if (allSavingGoals[k].id == goalId)
                {
                    goalIndex = k;
                    break;
                }
            if (goalIndex < 0)
                continue; /* 找不到对应目标，这一笔丢弃 */
            g = &allSavingGoals[goalIndex];
            if (g->depositCount >= MAX_GOAL_DEPOSIT_COUNT)
                continue;
            {
                GoalDeposit *d = &g->deposits[g->depositCount++];
                d->depositAccountId = atoi(fld[1]);
                d->depositAmount = atof(fld[2]);
                copyStringLimited(d->depositDate, fld[3], 12);
            }
        }
        else if (sect == 6)
        {
            int n = splitDelimitedLine(p, fld, 4);
            MonthlyBudget *b;
            if (n < 2 || monthlyBudgetCount >= MAX_MONTHLY_BUDGET_COUNT)
                continue;
            b = &allMonthlyBudgets[monthlyBudgetCount++];
            memset(b, 0, sizeof(MonthlyBudget));
            copyStringLimited(b->month, fld[0], 8);
            b->totalBudgetAmount = atof(fld[1]);
            if (n >= 3 && fld[2][0])
            {
                char textBuffer[512], *q, *c;
                copyStringLimited(textBuffer, fld[2], 512);
                q = textBuffer;
                while (q && *q && b->categoryBudgetCount < MAX_BUDGET_CATEGORY_COUNT)
                {
                    c = strchr(q, ',');
                    if (c)
                        *c = 0;
                    {
                        char *colon = strchr(q, ':');
                        if (colon)
                        {
                            *colon = 0;
                            copyStringLimited(b->primaryCategory[b->categoryBudgetCount], trimWhitespace(q), 24);
                            b->categoryAmounts[b->categoryBudgetCount] = atof(colon + 1);
                            b->categoryBudgetCount++;
                        }
                    }
                    if (!c)
                        break;
                    q = c + 1;
                }
            }
        }
    }
    fclose(f);

    /* 校正自增 id，避免与已有记录冲突 */
    {
        int i;
        for (i = 0; i < accountRecordCount; i++)
            if (allAccountRecords[i].id >= nextAccountId)
                nextAccountId = allAccountRecords[i].id + 1;
        for (i = 0; i < billRecordCount; i++)
            if (allBillRecords[i].id >= nextBillId)
                nextBillId = allBillRecords[i].id + 1;
        for (i = 0; i < templateCount; i++)
            if (allTemplates[i].id >= nextTemplateId)
                nextTemplateId = allTemplates[i].id + 1;
        for (i = 0; i < recurringRuleCount; i++)
            if (allRecurringRules[i].id >= nextRecurringId)
                nextRecurringId = allRecurringRules[i].id + 1;
        for (i = 0; i < savingGoalCount; i++)
            if (allSavingGoals[i].id >= nextGoalId)
                nextGoalId = allSavingGoals[i].id + 1;
    }
}

/* =====================================================================
 *  二、备份与回滚（保留最近 5 个版本）
 * ===================================================================== */

/* 二进制方式复制文件，备份时用 */
static int copyBinaryFile(const char *from, const char *to)
{
    FILE *fi = fopen(from, "rb");
    FILE *fo;
    char textBuffer[4096];
    size_t n;
    if (!fi)
        return 0;
    fo = fopen(to, "wb");
    if (!fo)
    {
        fclose(fi);
        return 0;
    }
    while ((n = fread(textBuffer, 1, sizeof(textBuffer), fi)) > 0)
        fwrite(textBuffer, 1, n, fo);
    fclose(fi);
    fclose(fo);
    return 1;
}

/* 扫描 backup 目录，把所有备份文件列出来 */
static int collectBackupFileList(BackupFileItem *items, int maxN)
{
    WIN32_FIND_DATAA fd;
    HANDLE h;
    int n = 0;
    char searchPattern[PATH_TEXT_MAX_LEN + 8];
    snprintf(searchPattern, sizeof(searchPattern), "%s\\*.db", activeBackupFolder);
    h = FindFirstFileA(searchPattern, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    do
    {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && n < maxN)
        {
            FILETIME ft;
            SYSTEMTIME st;
            struct tm tmv;
            copyStringLimited(items[n].name, fd.cFileName, 64);
            snprintf(items[n].path, sizeof(items[n].path), "%s/%s", activeBackupFolder, fd.cFileName);
            items[n].size = fd.nFileSizeLow;
            FileTimeToLocalFileTime(&fd.ftLastWriteTime, &ft);
            FileTimeToSystemTime(&ft, &st);
            memset(&tmv, 0, sizeof(tmv));
            tmv.tm_year = st.wYear - 1900;
            tmv.tm_mon = st.wMonth - 1;
            tmv.tm_mday = st.wDay;
            tmv.tm_hour = st.wHour;
            tmv.tm_min = st.wMinute;
            tmv.tm_sec = st.wSecond;
            items[n].mtime = mktime(&tmv);
            n++;
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return n;
}

/* 把备份列表按时间从新到旧排序 */
static void sortBackupListByTime(BackupFileItem *a, int n)
{
    int i, j;
    for (i = 1; i < n; i++)
    {
        BackupFileItem t = a[i];
        j = i - 1;
        while (j >= 0 && a[j].mtime < t.mtime)
        {
            a[j + 1] = a[j];
            j--;
        }
        a[j + 1] = t;
    }
}

/* 备份数量超过 BACKUP_KEEP 时删掉最早的 */
static void removeExcessBackupFiles(void)
{
    BackupFileItem items[32];
    int n = collectBackupFileList(items, 32);
    int i;
    if (n <= BACKUP_KEEP_COUNT)
        return;
    sortBackupListByTime(items, n);
    for (i = BACKUP_KEEP_COUNT; i < n; i++)
        DeleteFileA(items[i].path);
}

/* 立即生成一个带时间戳的备份文件 */
static int createBackupSnapshot(const char *tag)
{
    char name[PATH_TEXT_MAX_LEN + 64];
    char ts[32];
    time_t t = time(NULL);
    struct tm *lt = localtime(&t);
    strftime(ts, sizeof(ts), "%Y%m%d_%H%M%S", lt);
    snprintf(name, sizeof(name), "%s/backup_%s_%s.db", activeBackupFolder, ts, tag);
    if (!copyBinaryFile(activeDataFilePath, name))
        return 0;
    removeExcessBackupFiles();
    return 1;
}

/* 数据有改动才自动备份，避免生成重复文件 */
void autoBackupIfDataChanged(void)
{
    BackupFileItem items[32];
    int n = collectBackupFileList(items, 32);
    int i;
    time_t t = time(NULL);
    for (i = 0; i < n; i++)
        if (strstr(items[i].name, "auto") && t - items[i].mtime < 1800)
            return;
    createBackupSnapshot("auto");
}

/* =====================================================================
 *  三、CSV 导入导出（容错与重复检测）
 * ===================================================================== */

/* GBK 转 UTF-8，导出 CSV 时用，防止 Excel 打开乱码 */
static void convertAnsiTextToUtf8(const char *src, char *dst, int capacity)
{
    WCHAR wbuf[2048];
    int n = MultiByteToWideChar(CP_ACP, 0, src, -1, wbuf, 2048);
    if (n <= 0)
    {
        copyStringLimited(dst, src, capacity);
        return;
    }
    if (WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, dst, capacity, NULL, NULL) <= 0)
        copyStringLimited(dst, src, capacity);
}

/* UTF-8 转 GBK，读入别人做的 CSV 时用 */
static void convertUtf8TextToAnsi(const char *src, char *dst, int capacity)
{
    WCHAR wbuf[2048];
    int n = MultiByteToWideChar(CP_UTF8, 0, src, -1, wbuf, 2048);
    if (n <= 0)
    {
        copyStringLimited(dst, src, capacity);
        return;
    }
    if (WideCharToMultiByte(CP_ACP, 0, wbuf, -1, dst, capacity, NULL, NULL) <= 0)
        copyStringLimited(dst, src, capacity);
}

/* 给 CSV 字段加引号并处理字段里的逗号和引号 */
static void escapeCsvField(const char *s, char *outputText, int capacity)
{
    int i, k = 0, need = 0;
    for (i = 0; s[i]; i++)
        if (s[i] == ',' || s[i] == '"' || s[i] == '\n')
        {
            need = 1;
            break;
        }
    if (!need)
    {
        copyStringLimited(outputText, s, capacity);
        return;
    }
    if (k < capacity - 1)
        outputText[k++] = '"';
    for (i = 0; s[i] && k < capacity - 2; i++)
    {
        if (s[i] == '"')
        {
            if (k < capacity - 3)
                outputText[k++] = '"';
        }
        outputText[k++] = s[i];
    }
    outputText[k++] = '"';
    outputText[k] = 0;
}

/* 导出全部账单到 CSV 文件 */
static int exportAllBillsToCsvFile(const char *path)
{
    FILE *f = fopen(path, "wb");
    int i;
    char line[1200], u8[2400];
    if (!f)
        return 0;
    fprintf(f, "\xEF\xBB\xBF");
    convertAnsiTextToUtf8("日期,类型,一级分类,二级分类,金额,账户,对方账户,手续费,备注,标签\n", u8, sizeof(u8));
    fprintf(f, "%s", u8);

    rebuildSortedBillIndex();
    for (i = 0; i < sortedBillCount; i++)
    {
        BillRecord *b = &allBillRecords[sortedBillIndexList[i]];
        char e1[80], e2[80], e3[200], e4[140];
        escapeCsvField(b->primaryCategory, e1, sizeof(e1));
        escapeCsvField(b->secondaryCategory, e2, sizeof(e2));
        escapeCsvField(b->noteText, e3, sizeof(e3));
        escapeCsvField(b->tagText, e4, sizeof(e4));
        sprintf(line, "%s,%s,%s,%s,%.2f,%s,%s,%.2f,%s,%s\n",
                b->billDate, getBillTypeName(b->type), e1, e2, b->amount,
                getAccountNameById(b->accountId),
                b->type == BILL_TYPE_TRANSFER ? getAccountNameById(b->targetAccountId) : "",
                b->transferFee, e3, e4);
        convertAnsiTextToUtf8(line, u8, sizeof(u8));
        fprintf(f, "%s", u8);
    }
    fclose(f);
    return 1;
}

/* 从一行 CSV 里取下一个字段，支持双引号包裹 */
static char *readNextCsvField(char **pp)
{
    char *p = *pp;
    char *start = p;
    int inQuote = 0;
    if (!p)
        return NULL;
    while (*p)
    {
        if (*p == '"')
            inQuote = !inQuote;
        else if (*p == ',' && !inQuote)
            break;
        p++;
    }
    if (*p == ',')
    {
        *p = 0;
        *pp = p + 1;
    }
    else
        *pp = p;
    /* 去引号 */
    if (start[0] == '"')
    {
        int len = (int)strlen(start);
        int i, k = 0;
        for (i = 1; i < len; i++)
        {
            if (start[i] == '"' && start[i + 1] == '"')
            {
                start[k++] = '"';
                i++;
            }
            else if (start[i] == '"')
                continue;
            else
                start[k++] = start[i];
        }
        start[k] = 0;
    }
    return start;
}

/* 从 CSV 导入账单：坏行提示后跳过，重复记录自动识别 */
CsvImportResult importBillsFromCsvFile(const char *path)
{
    CsvImportResult r;
    FILE *f;
    char line[2048];
    int lineNo = 0;
    int utf8 = 0;

    memset(&r, 0, sizeof(r));
    f = fopen(path, "rb");
    if (!f)
    {
        copyStringLimited(r.msg, "文件打不开", sizeof(r.msg));
        return r;
    }

    while (fgets(line, sizeof(line), f))
    {
        char *p = line;
        char *fld[16];
        int n, i;
        char *q;
        int type;
        Money amountValue;
        char dateText[12];
        char accNameIn[40];
        int accId;

        lineNo++;
        if (lineNo == 1)
        {
            if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB)
            {
                utf8 = 1;
                p += 3;
            }
            else if (strstr(p, "日期"))
            { /* 表头，跳过 */
            }
        }
        if (utf8)
        {
            char conv[2048];
            convertUtf8TextToAnsi(p, conv, sizeof(conv));
            copyStringLimited(line, conv, sizeof(line));
            p = line;
        }
        p = trimWhitespace(p);
        if (*p == 0)
            continue;
        if (lineNo == 1 && (strstr(p, "日期") || strstr(p, "dateText")))
            continue;

        q = p;
        n = 0;
        while (n < 16)
        {
            char *one = readNextCsvField(&q);
            if (!one)
                break;
            fld[n++] = one;
            if (!*q)
                break;
        }
        if (n < 5)
        {
            r.bad++;
            continue;
        }

        /* 日期 */
        {
            char norm[12];
            if (!isValidDateText(fld[0]))
            {
                /* 允许 2026/12/29 这类写法 */
                normalizeDateText(fld[0], norm);
                if (!isValidDateText(norm))
                {
                    r.bad++;
                    continue;
                }
            }
            else
                copyStringLimited(norm, fld[0], 12);
            copyStringLimited(dateText, norm, 12);
        }

        type = parseBillTypeName(fld[1]);
        if (strcmp(fld[1], "支出") && strcmp(fld[1], "收入") && strcmp(fld[1], "转账") &&
            strcmp(fld[1], "0") && strcmp(fld[1], "1") && strcmp(fld[1], "2"))
        {
            r.bad++;
            continue;
        }

        if (!fld[4][0])
        {
            r.bad++;
            continue;
        }
        amountValue = parseMoneyText(fld[4]);
        if (amountValue <= 0.0001)
        {
            r.bad++;
            continue;
        }

        copyStringLimited(accNameIn, n > 5 ? fld[5] : "", sizeof(accNameIn));
        accId = accNameIn[0] ? findAccountIdByName(accNameIn) : (accountRecordCount ? allAccountRecords[0].id : 0);
        if (!accId && accNameIn[0])
            accId = addAccount(accNameIn, 2, 0);
        if (!accId && accountRecordCount)
            accId = allAccountRecords[0].id;

        /* 重复检测：日期 + 类型 + 分类 + 金额 + 备注 全同 */
        {
            int dup = 0;
            for (i = 0; i < billRecordCount; i++)
            {
                BillRecord *b = &allBillRecords[i];
                if (b->type != type)
                    continue;
                if (strcmp(b->billDate, dateText))
                    continue;
                if (strcmp(b->primaryCategory, n > 2 ? fld[2] : ""))
                    continue;
                if (strcmp(b->secondaryCategory, n > 3 ? fld[3] : ""))
                    continue;
                if (fabs(b->amount - amountValue) > 0.005)
                    continue;
                if (strcmp(b->noteText, n > 8 ? fld[8] : ""))
                    continue;
                dup = 1;
                break;
            }
            if (dup)
            {
                r.dup++;
                continue;
            }
        }

        if (type == BILL_TYPE_TRANSFER)
        {
            int to = n > 6 && fld[6][0] ? findAccountIdByName(fld[6]) : 0;
            if (!to && n > 6 && fld[6][0])
                to = addAccount(fld[6], 2, 0);
            addBillRecord(BILL_TYPE_TRANSFER, amountValue, "", "", accId, to ? to : accId,
                          n > 7 ? parseMoneyText(fld[7]) : 0, dateText,
                          n > 8 ? fld[8] : "", n > 9 ? fld[9] : "", 0);
        }
        else
        {
            addBillRecord(type, amountValue, n > 2 ? fld[2] : "", n > 3 ? fld[3] : "",
                          accId, 0, 0, dateText,
                          n > 8 ? fld[8] : "", n > 9 ? fld[9] : "", 0);
        }
        r.ok++;
    }
    fclose(f);

    if (r.ok == 0 && r.bad == 0 && r.dup == 0)
        copyStringLimited(r.msg, "没有可导入的数据行", sizeof(r.msg));
    return r;
}

/* =====================================================================
 *  四、首次运行的演示数据
 * ===================================================================== */

/* 首次运行（没有任何数据）时写入一批演示数据 */
void loadDemoDataIfFirstRun(void)
{
    static const struct
    {
        const char *n;
        Money a;
        const char *primaryCategoryName;
        const char *secondaryCategoryName;
    } def[3] = {
        {"午餐", 15, "餐饮", "午餐"},
        {"咖啡", 20, "餐饮", "零食"},
        {"地铁通勤", 5, "交通", "地铁"}};
    int i;

    /* 账户不再自动创建：新建用户的账本是空的，账户由用户自己去【账户与转账】里建。
       这里只补 3 个常用记账模板，方便上手。 */
    if (templateCount == 0)
    {
        for (i = 0; i < 3; i++)
        {
            QuickTemplate *t;
            if (templateCount >= MAX_TEMPLATE_COUNT)
                break;
            t = &allTemplates[templateCount++];
            memset(t, 0, sizeof(QuickTemplate));
            t->id = nextTemplateId++;
            copyStringLimited(t->name, def[i].n, 32);
            t->type = BILL_TYPE_EXPENSE;
            t->amount = def[i].a;
            copyStringLimited(t->primaryCategory, def[i].primaryCategoryName, 24);
            copyStringLimited(t->secondaryCategory, def[i].secondaryCategoryName, 24);
            t->accountId = accountRecordCount > 0 ? allAccountRecords[0].id : 0;
        }
    }
}

/* =====================================================================
 *  十一、页面：年度报告
 * ===================================================================== */

/* 页面：年度报告（全年趋势、Top5 分类、月均储蓄率） */
void showAnnualReportPage(void)
{
    int selectedYear = getCurrentYear(); /* 当前查看的年份，可用 < > 切换 */
    char commandText[64];

    for (;;)
    {
        /* 数据交给 data 模块算：页面这边只负责"怎么显示" */
        AnnualReportData report = buildAnnualReportForYear(selectedYear);
        char incomeText[40], expenseText[40], balanceText[40], rateText[24];
        int index;

        formatMoneyText(report.totalIncome, incomeText);
        formatMoneyText(report.totalExpense, expenseText);
        formatMoneyText(report.balanceAmount, balanceText);
        sprintf(rateText, "%.1f%%", report.savingRatePercent);

        beginPageFrame("年度报告");
        moveCursorTo(2, 2);
        setTextColor(UI_WEAK);
        printf("年份：");
        restoreDefaultColor();
        setTextColor(UI_WARN);
        printf("%d", selectedYear);
        restoreDefaultColor();
        printf("    [<] 上一年   [>] 下一年");

        /* ---- 四张汇总卡片：收入 / 支出 / 结余 / 储蓄率 ---- */
        moveCursorTo(2, 4);
        setTextColor(UI_WEAK);
        printf("全年收入");
        moveCursorTo(2, 5);
        setTextColor(UI_INCOME);
        printf("￥%s", incomeText);
        moveCursorTo(28, 4);
        setTextColor(UI_WEAK);
        printf("全年支出");
        moveCursorTo(28, 5);
        setTextColor(UI_EXPENSE);
        printf("￥%s", expenseText);
        moveCursorTo(54, 4);
        setTextColor(UI_WEAK);
        printf("全年结余");
        moveCursorTo(54, 5);
        setTextColor(report.balanceAmount >= 0 ? UI_MAIN : UI_EXPENSE);
        printf("￥%s", balanceText);
        moveCursorTo(80, 4);
        setTextColor(UI_WEAK);
        printf("月均储蓄率");
        moveCursorTo(80, 5);
        setTextColor(UI_STRONG);
        printf("%s", rateText);
        restoreDefaultColor();

        /* ---- 12 个月收支双色柱状图 ---- */
        drawSectionHeaderAt(7, "全年收支趋势");
        drawMonthlyBarChart(14, 19, 10, 7,
                            report.monthlyIncome, report.monthlyExpense, 12, 1);
        moveCursorTo(2, 11);
        setTextColor(UI_INCOME);
        printf("==== 收入");
        moveCursorTo(2, 12);
        setTextColor(UI_EXPENSE);
        printf("==== 支出");
        restoreDefaultColor();

        /* ---- 全年支出前 5 名分类 ---- */
        drawSectionHeaderAt(23, "全年 Top 5 支出分类");
        if (report.topCategoryCount == 0)
        {
            moveCursorTo(4, 25);
            setTextColor(UI_WEAK);
            printf("该年暂无支出记录");
            restoreDefaultColor();
        }
        else
        {
            for (index = 0; index < report.topCategoryCount; index++)
            {
                CategorySummary *category = &report.topCategories[index];
                char amountText[40];
                double percent = report.totalExpense > 0
                                     ? category->totalAmount / report.totalExpense
                                     : 0;

                formatMoneyText(category->totalAmount, amountText);
                moveCursorTo(4, 25 + index);
                setTextColor(UI_WEAK);
                printf("%d. ", index + 1);
                restoreDefaultColor();
                printLeftAligned(category->name, 8);
                drawProgressBar(26, percent, pieChartTextColors[index % 3]);
                printf("  %10s  %5.1f%%  %d 笔\n",
                       amountText, percent * 100, category->billCount);
                restoreDefaultColor();
            }
        }

        /* ---- 储蓄率口径说明 ---- */
        drawSectionHeaderAt(31, "月均储蓄率说明");
        moveCursorTo(4, 33);
        printf("储蓄率 =（全年收入 - 全年支出）/ 全年收入 = ");
        setTextColor(UI_MAIN);
        printf("%s\n", rateText);
        restoreDefaultColor();
        moveCursorTo(4, 34);
        setTextColor(UI_WEAK);
        printf("健康区间 25%% - 50%%：低于 10%% 说明支出压力偏大，高于 60%% 可考虑配置理财。");
        restoreDefaultColor();

        drawFooterHint("[<]上一年 [>]下一年 [q]返回");
        moveCursorTo(0, screenRowCount - 2);
        setTextColor(UI_MAIN);
        printf("命令> ");
        restoreDefaultColor();
        readInputLine(commandText, sizeof(commandText));

        if (commandText[0] == '<')
            selectedYear--;
        else if (commandText[0] == '>')
            selectedYear++;
        else if (commandText[0] == 'q' || commandText[0] == 0)
            return;
    }
}

/* ---------------------------------------------------------------------
 *  年度报告的数据汇总
 *  说明：这一块是"年度报告"功能的另一半——把 12 个月的趋势、全年 Top5
 *        分类、储蓄率一次算好，页面拿过去直接画，页面里不再做统计。
 * --------------------------------------------------------------------- */
AnnualReportData buildAnnualReportForYear(int year)
{
    AnnualReportData report;
    int monthIndex;

    memset(&report, 0, sizeof(report));
    report.year = year;

    /* 1. 12 个月的收入、支出序列（柱状图数据） */
    buildYearMonthlySeries(year, report.monthlyIncome, report.monthlyExpense);
    for (monthIndex = 0; monthIndex < 12; monthIndex++)
    {
        report.totalIncome += report.monthlyIncome[monthIndex];
        report.totalExpense += report.monthlyExpense[monthIndex];
    }

    /* 2. 结余与储蓄率 */
    report.balanceAmount = report.totalIncome - report.totalExpense;
    report.savingRatePercent = report.totalIncome > 0.005
                                   ? (double)report.balanceAmount / report.totalIncome * 100.0
                                   : 0.0;

    /* 3. 全年支出 Top5 分类（summarizeYearCategoryTotals 内部按金额降序） */
    report.topCategoryCount = summarizeYearCategoryTotals(
        year, BILL_TYPE_EXPENSE, report.topCategories, 5);

    return report;
}

/* =====================================================================
 *  十五、页面：数据中心
 * ===================================================================== */

/* 页面：数据中心（CSV 导入导出、备份与回滚） */
void showDataCenterPage(void)
{
    char cmd[320];
    for (;;)
    {
        BackupFileItem items[32];
        int n, i;
        Money ti = 0, to = 0;

        beginPageFrame("数据中心");
        moveCursorTo(2, 2);
        setTextColor(UI_WEAK);
        printf("CSV 导入导出、本地备份与版本回滚");
        restoreDefaultColor();

        drawSectionHeader("数据概况");
        {
            int k;
            for (k = 0; k < billRecordCount; k++)
            {
                if (allBillRecords[k].type == BILL_TYPE_INCOME)
                    ti += allBillRecords[k].amount;
                else if (allBillRecords[k].type == BILL_TYPE_EXPENSE)
                    to += allBillRecords[k].amount;
            }
            printf("  账单 %d 条    账户 %d 个    模板 %d 个    周期规则 %d 条    储蓄目标 %d 个\n",
                   billRecordCount, accountRecordCount, templateCount, recurringRuleCount, savingGoalCount);
            {
                char a[40], b[40];
                formatMoneyText(ti, a);
                formatMoneyText(to, b);
                printf("  累计收入 ");
                setTextColor(UI_INCOME);
                printf("%s", a);
                restoreDefaultColor();
                printf("    累计支出 ");
                setTextColor(UI_EXPENSE);
                printf("%s\n", b);
                restoreDefaultColor();
            }
            setTextColor(UI_WEAK);
            printf("  当前用户：%s\n", currentUserIndex >= 0 ? allUserAccounts[currentUserIndex].userName : "（未登录）");
            printf("  数据文件：%s（纯文本，可用记事本直接查看）\n", activeDataFilePath);
            restoreDefaultColor();
        }

        drawSectionHeader("CSV 导入导出");
        printf("  [1] 导出全部明细（文件名自动带上用户名和导出时间，UTF-8 带 BOM，Excel 可直接打开）\n");
        printf("  [2] 从 CSV 导入（容错：坏行跳过并统计，重复记录自动忽略）\n");

        drawSectionHeader("备份与回滚");
        n = collectBackupFileList(items, 32);
        sortBackupListByTime(items, n);
        printf("  共 %d 个备份（最多保留 %d 个）    [3] 立即备份    [4] 回滚\n",
               n, BACKUP_KEEP_COUNT);
        for (i = 0; i < n && i < 6; i++)
        {
            struct tm *lt = localtime(&items[i].mtime);
            char ts[32];
            strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", lt);
            printf("    %d) %s   %ld 字节\n", i + 1, ts, items[i].size);
        }
        if (n == 0)
        {
            setTextColor(UI_WEAK);
            printf("    （暂无备份，程序启动和每次修改后会自动备份）\n");
            restoreDefaultColor();
        }

        drawSectionHeader("危险操作");
        printf("  [9] 清空全部数据（会先自动备份一次）\n");

        drawFooterHint("[1]导出 [2]导入 [3]备份 [4]回滚 [5]打开数据目录 [q]返回");
        moveCursorTo(0, screenRowCount - 2);
        setTextColor(UI_MAIN);
        printf("命令> ");
        restoreDefaultColor();
        readInputLine(cmd, sizeof(cmd));

        if (cmd[0] == '1')
        {
            char csvPath[PATH_TEXT_MAX_LEN];
            buildExportCsvPath(csvPath, sizeof(csvPath));
            if (exportAllBillsToCsvFile(csvPath))
                showFileResultOnPage("导出成功", csvPath);
            else
                showCenterToast("导出失败");
        }
        else if (cmd[0] == '2')
        {
            char path[PATH_TEXT_MAX_LEN];
            clearConsoleRow(screenRowCount - 2);       /* 修复：清掉"命令> 2"残留，再打印路径提示 */
            moveCursorTo(0, screenRowCount - 2);
            printf("  CSV 路径（回车 = 本用户目录下最新的 export_*.csv）: ");
            readInputLine(path, sizeof(path));
            if (!path[0])
            {
                /* 不填就用本用户目录里最近一次导出的文件 */
                WIN32_FIND_DATAA fd;
                HANDLE h;
                char searchPattern[PATH_TEXT_MAX_LEN + 8];
                FILETIME newestTime;
                int found = 0;
                snprintf(searchPattern, sizeof(searchPattern), "%s\\export_*.csv", activeUserFolder);
                h = FindFirstFileA(searchPattern, &fd);
                if (h != INVALID_HANDLE_VALUE)
                {
                    do
                    {
                        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                            (!found || CompareFileTime(&fd.ftLastWriteTime, &newestTime) > 0))
                        {
                            newestTime = fd.ftLastWriteTime;
                            snprintf(path, sizeof(path), "%s/%s", activeUserFolder, fd.cFileName);
                            found = 1;
                        }
                    } while (FindNextFileA(h, &fd));
                    FindClose(h);
                }
                if (!found)
                {
                    showCenterToast("本用户目录下还没有导出过 CSV");
                    continue;
                }
            }
            {
                CsvImportResult r = importBillsFromCsvFile(path);
                char msg[200];
                if (r.msg[0])
                    snprintf(msg, sizeof(msg), "%s", r.msg);
                else
                    snprintf(msg, sizeof(msg), "成功 %d · 重复跳过 %d · 坏行 %d", r.ok, r.dup, r.bad);
                saveAllDataToFile();
                autoBackupIfDataChanged();
                showCenterToast("导入完成");
                clearConsoleRow(screenRowCount - 7);   /* 修复：先清整行再写导入结果，避免压在旧页面内容/提示条上 */
                moveCursorTo(2, screenRowCount - 7);
                setTextColor(UI_STRONG);
                printf("导入完成：%s", msg);
                restoreDefaultColor();
                {
                    char fullPath[PATH_TEXT_MAX_LEN];
                    getAbsolutePathText(path, fullPath, sizeof(fullPath));
                    clearConsoleRow(screenRowCount - 6);   /* 修复：文件路径行也先清整行 */
                    moveCursorTo(2, screenRowCount - 6);
                    setTextColor(UI_WEAK);
                    printf("文件：%s", fullPath);
                    restoreDefaultColor();
                }
                clearConsoleRow(screenRowCount - 2);   /* 修复：清掉长的 CSV 路径提示残留，再显示按回车提示 */
                moveCursorTo(0, screenRowCount - 2);
                printf("  按回车继续...");
                readInputLine(cmd, sizeof(cmd));
            }
        }
        else if (cmd[0] == '3')
        {
            saveAllDataToFile();
            if (createBackupSnapshot("manual"))
                showCenterToast("备份完成");
            else
                showCenterToast("备份失败");
        }
        else if (cmd[0] == '4')
        {
            int k = askIntegerValue("回滚到第几个备份 (0 取消)", 0);
            if (k >= 1 && k <= n)
            {
                if (askYesNo("回滚会覆盖当前数据，确认?"))
                {
                    createBackupSnapshot("before_rollback");
                    if (copyBinaryFile(items[k - 1].path, activeDataFilePath))
                    {
                        loadAllDataFromFile();
                        loadDemoDataIfFirstRun();
                        showCenterToast("回滚完成");
                    }
                    else
                        showCenterToast("回滚失败");
                }
            }
        }
        else if (cmd[0] == '5')
        {
            char openCommand[PATH_TEXT_MAX_LEN + 32];
            snprintf(openCommand, sizeof(openCommand), "start \"\" \"%s\"", activeUserFolder);
            system(openCommand);
        }
        else if (cmd[0] == '9')
        {
            if (askYesNo("确认清空全部数据?"))
            {
                if (askYesNo("再确认一次：此操作不可撤销!"))
                {
                    createBackupSnapshot("before_clear");
                    accountRecordCount = billRecordCount = templateCount = recurringRuleCount = savingGoalCount = monthlyBudgetCount = 0;
                    nextAccountId = nextBillId = nextTemplateId = nextRecurringId = nextGoalId = 1;
                    loadDemoDataIfFirstRun();
                    saveAllDataToFile();
                    showCenterToast("数据已清空");
                }
            }
        }
        else if (cmd[0] == 'q')
        {
            return;
        }
    }
}
