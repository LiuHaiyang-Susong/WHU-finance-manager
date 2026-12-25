/* =====================================================================
 *  data.h  ——  data 模块：导入导出、备份回滚与年度报告
 *  ---------------------------------------------------------------------
 *  负责人：成员 C
 *  职责  ：多用户（用户名单、注册登录、切换数据目录、注销）、纯文本数据读写、
 *          CSV 导入导出（容错与重复检测）、备份回滚、
 *          年度报告的数据汇总，以及"数据中心 / 年度报告"两个页面。
 *  说明  ：这里只放"函数声明 + 用法注释"，实现都在同名 .cpp 里；
 *          所有模块共用 common.h 里的数据类型、全局变量和工具函数。
 * ===================================================================== */

#ifndef PERSONAL_FINANCE_DATA_H
#define PERSONAL_FINANCE_DATA_H

#include "common.h"

/* =====================================================================
 *  对外接口（别的模块可以调用这些函数）
 * ===================================================================== */

/* ---- 多用户 ---- */

/* 读入用户名单 data/users.txt（密码明文）；没有文件就当作还没有用户 */
void loadUserListFromFile(void);

/* 把用户名单写回 data/users.txt */
void saveUserListToFile(void);

/* 按用户名查是第几个用户，找不到返回 -1 */
int findUserIndexByName(const char* userName);

/* 注册新用户：名字为空、重名、太长、带竖线都会失败；成功返回新用户下标 */
int registerUserAccount(const char* userName, const char* password);

/* 校验密码，一致返回 1 */
int verifyUserPassword(int userIndex, const char* password);

/* 把"当前用户"切到指定用户：拼出数据文件与备份目录路径，并建好目录 */
void switchToUserDataFolder(int userIndex);

/* 能不能注销当前加载的这份数据：所有账户余额都为 0、储蓄目标里没锁钱才允许。
   不满足时把原因写进 reasonText，返回 0 */
int canDeleteCurrentUser(char* reasonText, int capacity);

/* 注销指定用户：数据目录改名归档，再从名单里删掉；成功返回 1 */
int deleteUserAccount(int userIndex);

/* ---- 持久化 ---- */

/* 把内存里全部数据写回当前用户的数据文件 */
void saveAllDataToFile(void);

/* 从当前用户的数据文件读入全部数据 */
void loadAllDataFromFile(void);

/* 数据有改动才自动备份，避免生成重复文件 */
void autoBackupIfDataChanged(void);

/* 从 CSV 导入账单：坏行提示后跳过，重复记录自动识别 */
CsvImportResult importBillsFromCsvFile(const char* path);

/* 首次运行（没有任何数据）时写入一批演示数据 */
void loadDemoDataIfFirstRun(void);

/* 页面：年度报告（全年趋势、Top5 分类、月均储蓄率） */
void showAnnualReportPage(void);

/* 页面：数据中心（CSV 导入导出、备份与回滚） */
void showDataCenterPage(void);

/* 生成某一年的年度报告数据（趋势、Top5、储蓄率） */
AnnualReportData buildAnnualReportForYear(int year);

#endif /* PERSONAL_FINANCE_DATA_H */
