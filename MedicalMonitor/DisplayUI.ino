/**
 * ============================================================
 *  DisplayUI.ino  —  OLED 显示模块
 *  功能：
 *    ① 标题栏 + 状态栏
 *    ② 体温大字显示
 *    ③ BPM 数值显示
 *    ④ 呼吸波形绘制
 *  接口：
 *    ui_init()          — 初始化显示
 *    ui_update()        — 刷新全屏
 * ============================================================
 */

#include "Config.h"

// ---------- 绘制曲线（通用） ----------
// 注：使用快照版本，避免 UI 读取时的竞态条件
static void drawGraph(float* data, int yOffset, float scale, int bufIdxSnapshot)
{
    for (int i = 1; i < BREATH_BUFFER_SIZE; i++)
    {
        int idx1 = (bufIdxSnapshot + i) % BREATH_BUFFER_SIZE;
        int idx2 = (bufIdxSnapshot + i - 1) % BREATH_BUFFER_SIZE;

        int x1 = (i - 1) * GRAPH_X_STEP;
        int x2 = i * GRAPH_X_STEP;
        int y1 = yOffset - (int)(data[idx1] * scale);
        int y2 = yOffset - (int)(data[idx2] * scale);

        // 限制在屏幕范围内
        if (y1 < 0) y1 = 0;
        if (y2 < 0) y2 = 0;
        if (y1 > SCREEN_HEIGHT - 1) y1 = SCREEN_HEIGHT - 1;
        if (y2 > SCREEN_HEIGHT - 1) y2 = SCREEN_HEIGHT - 1;

        display.drawLine(x1, y1, x2, y2, SSD1306_WHITE);
    }
}

// ---------- 初始化 ----------
void ui_init()
{
    display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS);
    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
}

// ---------- 刷新显示 ----------
void ui_update()
{
    display.clearDisplay();

    // ===== 第1行：标题 =====
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.println(F("MEDICAL MONITOR"));
    display.drawFastHLine(0, 10, 128, SSD1306_WHITE);

    // ===== 第2行：状态 =====
    display.setCursor(0, 12);
    display.print(F("Tmp:"));
    if (g_feverState) display.print(F("FEVER "));
    else display.print(F("OK "));
    display.print(F(" Br:"));
    if (g_breathValid) display.print(F("YES"));
    else display.print(F("NO"));

    // ===== 第3行：体温大字 =====
    display.setTextSize(2);
    display.setCursor(0, 20);
    display.print(g_stableTemp, 1);
    display.print(F("C"));

    // ===== 第4行：BPM =====
    display.setTextSize(1);
    display.setCursor(0, 40);
    display.print(F("BPM: "));
    if (g_breathValid)
    {
        display.print(g_bpm, 1);
    }
    else
    {
        display.print(F("--"));
    }

    // ===== 底部：呼吸波形曲线 =====
    // 只在检测到呼吸信号时绘制，使用快照避免竞态
    if (g_breathValid)
    {
        drawGraph(g_breathBuf, GRAPH_BREATH_Y, GRAPH_BREATH_SCALE, g_bufIdxSnapshot);
    }

    // 提示：温度曲线已移除，体温以数字为主显示
    // 如需恢复温度曲线，取消下面注释
    // drawGraph(g_tempBuf, GRAPH_TEMP_Y, GRAPH_TEMP_SCALE);

    display.display();
}
