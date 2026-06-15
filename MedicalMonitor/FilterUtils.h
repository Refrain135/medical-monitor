/**
 * ============================================================
 *  FilterUtils.h  —  滤波工具函数（纯内联，无状态）
 * ============================================================
 *  可在此添加新的滤波算法，供 Temperature / BreathDetect 调用
 * ============================================================
 */

#ifndef FILTERUTILS_H
#define FILTERUTILS_H

#include <Arduino.h>
#include "Config.h"

// ---------- 中值滤波 ----------
// 对数组 data[] 的前 n 个元素取中值，会破坏原数组顺序
inline float medianFilter(float data[], int n)
{
    // 冒泡排序（n 很小，无需优化）
    for (int i = 0; i < n - 1; i++)
    {
        for (int j = 0; j < n - 1 - i; j++)
        {
            if (data[j] > data[j + 1])
            {
                float t = data[j];
                data[j] = data[j + 1];
                data[j + 1] = t;
            }
        }
    }
    return data[n / 2];
}

// ---------- 一阶低通滤波 ----------
//  out = alpha * in + (1 - alpha) * prev
//  alpha 越小越平滑
inline float lowPassFilter(float in, float prev, float alpha)
{
    return alpha * in + (1.0f - alpha) * prev;
}

// ---------- 一阶高通滤波 ----------
//  提取高频波动分量，滤除直流偏置
//  out = alpha * (in - prev_in) + alpha * prev_out
inline float highPassFilter(float in, float prevIn, float prevOut, float alpha)
{
    return alpha * (prevOut + in - prevIn);
}

// ---------- 滑动平均 ----------
//  也可直接用环形缓冲区手动求和，此处保留作为备选
inline float movingAverage(float newVal, float sum, float* buf, int idx, int n)
{
    sum -= buf[idx];
    buf[idx] = newVal;
    sum += buf[idx];
    return sum / n;
}

#endif

