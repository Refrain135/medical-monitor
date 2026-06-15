/**
 * ============================================================
 *  Temperature.ino  —  温度处理模块
 *  功能：
 *    ① 高频采集 → 中值滤波 → 低通平滑 → 稳定体温值
 *    ② 发烧状态判断
 *  接口：
 *    temp_init()              — 初始化
 *    temp_process(raw)        — 喂入原始数据，更新 g_stableTemp
 *    temp_getStable()         — 获取当前稳定体温
 *    temp_isFever()           — 获取发烧状态
 *    temp_setCalib(K, B)      — 运行时修改校准参数（调参接口）
 * ============================================================
 */

#include "Config.h"
#include "FilterUtils.h"

// 模块内部状态
static float s_smoothTemp = 25.0f;   // 低通滤波后的平滑值
static float s_sampleBuf[TEMP_SAMPLE_COUNT];  // 中值滤波缓冲
static int   s_sampleCount = 0;
static unsigned long s_lastUpdate = 0;

// 校准参数（初始值来自 Config.h，可在运行时修改）
static float s_calibK = TEMP_CALIB_K;
static float s_calibB = TEMP_CALIB_B;

// ---------- 初始化 ----------
void temp_init()
{
    s_smoothTemp = 25.0f;
    s_sampleCount = 0;
    s_lastUpdate = 0;
}

// ---------- 运行时修改校准参数（调参接口） ----------
void temp_setCalib(float K, float B)
{
    s_calibK = K;
    s_calibB = B;
}

// ---------- 获取当前校准参数 ----------
void temp_getCalib(float* K, float* B)
{
    *K = s_calibK;
    *B = s_calibB;
}

// ---------- 核心处理函数 ----------
void temp_process(float rawTemp)
{
    unsigned long now = millis();

    // 1. 校准转换
    float calibrated = s_calibK * rawTemp + s_calibB;

    // 2. 填充中值滤波缓冲
    s_sampleBuf[s_sampleCount] = calibrated;
    s_sampleCount++;

    // 3. 收集够样本后做中值滤波
    if (s_sampleCount >= TEMP_SAMPLE_COUNT)
    {
        float median = medianFilter(s_sampleBuf, TEMP_SAMPLE_COUNT);
        s_sampleCount = 0;  // 重置计数

        // 4. 一阶低通平滑
        s_smoothTemp = lowPassFilter(median, s_smoothTemp, TEMP_LPF_ALPHA);
    }

    // 5. 按固定间隔更新输出值（控制显示刷新率）
    if (now - s_lastUpdate >= TEMP_UPDATE_INTERVAL)
    {
        g_stableTemp = s_smoothTemp;
        s_lastUpdate = now;

        // 6. 发烧判断
        if (g_stableTemp > FEVER_HIGH) g_feverState = true;
        if (g_stableTemp < FEVER_LOW)  g_feverState = false;
    }
}

// ---------- 获取稳定体温 ----------
float temp_getStable()
{
    return g_stableTemp;
}

// ---------- 获取发烧状态 ----------
bool temp_isFever()
{
    return g_feverState;
}
