/* =====================================================================
 *  main.cpp  ——  程序入口
 *  ---------------------------------------------------------------------
 *  负责人：成员 D（与 ui 模块同一个人）
 *  职责  ：初始化控制台、登录、准备数据、跑主菜单循环。
 *          这里只做"调度"，具体功能都在 core / stat / data / ui 四个模块里。
 *  运行方式：
 *      直接运行 cli.exe 即可，没有任何启动参数。
 *      流程固定是：登录页 → 加载这个用户的账本 → 主菜单。
 *      CSV 导入在【数据中心】页里手动操作。
 * ===================================================================== */

#include "common.h"
#include "core.h"
#include "stat.h"
#include "data.h"
#include "ui.h"

/* 登录后的主菜单循环。
   返回 1 表示用户要"切换用户"（回到登录页），返回 0 表示退出整个程序 */
static int runMainMenuLoop(void)
{
    char cmd[64];
    while (1)
    {
        showMainMenuPage();
        readInputLine(cmd, sizeof(cmd));
        switch (cmd[0])
        {
        case '1':
            showOverviewPage();
            break;
        case '2':
            showRecordEntryPage();
            break;
        case '3':
            showBillListPage();
            break;
        case '4':
            showAccountManagePage();
            break;
        case '5':
            showStatisticsPage();
            break;
        case '6':
            showBudgetManagePage();
            break;
        case '7':
            showAnnualReportPage();
            break;
        case '8':
            showTemplateManagePage();
            break;
        case '9':
            showRecurringBillPage();
            break;
        case 'a':
        case 'A':
            showSavingGoalPage();
            break;
        case 'b':
        case 'B':
            showDataCenterPage();
            break;
        case 'c':
        case 'C':
            /* 切换用户：先把当前用户的数据落盘，再回到登录页 */
            saveAllDataToFile();
            return 1;
        case '0':
        case 'q':
        case 'Q':
            saveAllDataToFile();
            clearScreen();
            return 0;
        default:
            break;
        }
        saveAllDataToFile();
    }
}

/* 程序入口：登录 → 准备这个用户的数据 → 主菜单；切换用户时回到登录页重来 */
int main(void)
{
    initializeConsoleWindow();
    changeWorkingDirToExeFolder();
    _mkdir(USER_DATA_ROOT);
    loadUserListFromFile();

    while (1)
    {
        int loggedInUserIndex;

        /* 第一步：登录页（登录 / 注册 / 注销）。选"退出程序"时返回 -1 */
        loggedInUserIndex = showLoginPage();
        if (loggedInUserIndex < 0)
            return 0;

        /* 第二步：切到这个用户的数据目录，读档并做启动时的例行维护 */
        switchToUserDataFolder(loggedInUserIndex);
        loadAllDataFromFile();
        loadDemoDataIfFirstRun();
        saveAllDataToFile();
        autoBackupIfDataChanged();
        generateDueRecurringBills();
        saveAllDataToFile();

        /* 第三步：主菜单；返回 1 说明用户按了 c 要换人登录，回到循环开头 */
        if (!runMainMenuLoop())
            return 0;
    }
}
