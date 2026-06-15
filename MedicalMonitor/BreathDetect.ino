/**
 * ============================================================
 *  BreathDetect.ino  —  呼吸检测模块
 *  功能：
 *    ① 对原始温度信号做高通滤波 → 提取波动分量
 *    ② 自适应背景噪声跟踪 → 动态调整阈值
 *    ③ 峰值检测 → 计算呼吸频率 BPM
 *  接口：
 *    breath_init()                            — 初始化
 *    breath_process(rawTemp)                  — 喂入原始数据
 *    breath_getBPM()                          — 获取 BPM
 *    breath_isDetected()                      — 是否检测到有效呼吸
 *    breath_getWaveform()                     — 获取当前波形值（供绘图）
 *    breath_setPeakDiff(float)                — 调参：峰值差分阈值
 *    breath_setSignalThresh(float)            — 调参：信号幅度阈值
 *    breath_setHpfAlpha(float)                — 调参：高通滤波系数
 * ============================================================
 */

#include "Config.h"
#include "FilterUtils.h"

// ======================== 模块内部状态 ========================
// --- 高通滤波器状态 ---
static float s_prevIn  = 0.0f;    // 上一次输入
static float s_prevOut = 0.0f;    // 上一次输出
static float s_waveform = 0.0f;   // 当前波形值

// --- 自适应阈值 ---
static float s_noiseFloor = 0.01f;          // 背景噪声基线
static float s_peakHistory[BREATH_AVG_WINDOW]; // 最近峰值幅度记录
static int   s_peakIdx = 0;

// --- 峰值检测 ---
static bool  s_peakTriggered = false;
static unsigned long s_lastPeakTime = 0;
static float s_peakIntervals[BREATH_AVG_WINDOW]; // 最近周期时长
static int   s_intervalIdx = 0;
static int   s_intervalCount = 0;
static int   s_initCount = 0;  // 初值稳定计数器（跳过前 10 次采样）

// --- 可调参数（初始值来自 Config.h） ---
static float s_peakDiff     = BREATH_PEAK_DIFF;
static float s_signalThresh = BREATH_SIGNAL_THRESH;
static float s_hpfAlpha     = BREATH_HPF_ALPHA;

// ======================== 初始化 ========================
void breath_init()
{
    s_prevIn  = 0.0f;
    s_prevOut = 0.0f;
    s_waveform = 0.0f;
    s_peakTriggered = false;
    s_lastPeakTime = 0;
    s_peakIdx = 0;
    s_intervalIdx = 0;
    s_intervalCount = 0;
    s_noiseFloor = 0.01f;
    s_initCount = 0;  // 初值计数器重置

    for (int i = 0; i < BREATH_AVG_WINDOW; i++)
    {
        s_peakHistory[i] = 0.0f;
        s_peakIntervals[i] = 0.0f;
    }
}

// ======================== 调参接口 ========================
void breath_setPeakDiff(float val)     { s_peakDiff = val; }
void breath_setSignalThresh(float val) { s_signalThresh = val; }
void breath_setHpfAlpha(float val)     { s_hpfAlpha = val; }

// ======================== 核心处理 ========================
void breath_process(float rawTemp)
{
    unsigned long now = millis();

    // 0. 初值稳定期 — 跳过前 10 次采样，等系统达到稳定
    if (s_initCount < 10)
    {
        s_prevIn = rawTemp;
        s_prevOut = 0.0f;
        s_waveform = 0.0f;
        s_initCount++;
        return;  // 初值阶段不处理信号
    }

    // 1. 高通滤波 — 从温度信号中提取波动分量
    float hpfOut = highPassFilter(rawTemp, s_prevIn, s_prevOut, s_hpfAlpha);
    s_prevIn  = rawTemp;
    s_waveform = hpfOut;
    // ★ 注意：s_prevOut 暂不更新，留到峰值检测的差分计算完成后再更新

    // 2. 自适应噪声跟踪
    //    用指数移动平均估算噪声基线
    float absVal = fabs(hpfOut);
    if (absVal < s_noiseFloor * 1.5f)
    {
        // 安静时更新噪声基线
        s_noiseFloor = lowPassFilter(absVal, s_noiseFloor, 0.05f);
        if (s_noiseFloor < 0.005f) s_noiseFloor = 0.005f;
    }

    // 3. 动态阈值计算
    float dynamicPeakDiff = s_peakDiff;
    float dynamicSignalThresh = s_signalThresh;
    // 如果噪声较高，适当抬高阈值
    if (s_noiseFloor > 0.02f)
    {
        dynamicPeakDiff = s_peakDiff * (s_noiseFloor / 0.01f);
        dynamicSignalThresh = s_signalThresh * (s_noiseFloor / 0.01f);
    }

    // 4. 信号有效性判断
    float signalEnergy = absVal;
    bool signalPresent = (signalEnergy > dynamicSignalThresh);

    // 5. 峰值检测（仅当信号有效时）
    // 用上一次高通输出做差分，然后更新 s_prevOut
    float prevHpfOut = s_prevOut;
    s_prevOut = hpfOut;

    if (signalPresent)
    {
        float diff = hpfOut - prevHpfOut;

        // 上升沿超过阈值，且处于去抖时间之外
        if (diff > dynamicPeakDiff && !s_peakTriggered)
        {
            if (now - s_lastPeakTime > BREATH_REFRACTORY_MS)
            {
                // 记录峰值幅度（用于自适应）
                s_peakHistory[s_peakIdx] = signalEnergy;
                s_peakIdx = (s_peakIdx + 1) % BREATH_AVG_WINDOW;

                // 计算 BPM
                if (s_lastPeakTime > 0)
                {
                    float interval = (float)(now - s_lastPeakTime);
                    // 异常值剔除（太快或太慢）
                    float bpmVal = 60000.0f / interval;
                    if (bpmVal >= BREATH_BPM_MIN && bpmVal <= BREATH_BPM_MAX)
                    {
                        s_peakIntervals[s_intervalIdx] = interval;
                        s_intervalIdx = (s_intervalIdx + 1) % BREATH_AVG_WINDOW;
                        if (s_intervalCount < BREATH_AVG_WINDOW)
                            s_intervalCount++;
                    }
                }
                s_lastPeakTime = now;
                s_peakTriggered = true;
            }
        }
        if (diff < 0)
        {
            s_peakTriggered = false;
        }
    }

    // 6. 更新输出 BPM
    //    至少需要 2 个周期（3 个峰值）才可信赖
    if (s_intervalCount >= 2)
    {
        float sumInterval = 0;
        int count = s_intervalCount;
        for (int i = 0; i < count; i++)
        {
            sumInterval += s_peakIntervals[i];
        }
        float avgInterval = sumInterval / count;
        g_bpm = 60000.0f / avgInterval;
    }
    else
    {
        g_bpm = 0.0f;  // 样本不足，不输出有效 BPM
    }

    // 7. 有效信号超时判断
    if (now - s_lastPeakTime > BREATH_TIMEOUT_MS)
    {
        g_breathValid = false;
        g_bpm = 0.0f;
        s_intervalCount = 0;  // 清空历史，下次重新积累
    }
    else if (signalPresent)
    {
        g_breathValid = true;
    }


}

// ======================== 取值接口 ========================
float breath_getBPM()
{
    return g_bpm;
}

bool breath_isDetected()
{
    return g_breathValid;
}

float breath_getWaveform()
{
    return s_waveform;
}





