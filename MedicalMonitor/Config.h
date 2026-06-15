/**
 * ============================================================
 *  Config.h  —  集中参数配置
 *  修改本文件即可调整所有行为，无需改动其他逻辑代码
 * ============================================================
 *  调参指引：
 *    ① 温度校准类    → 见 [温度通道]
 *    ② 滤波平滑类    → 见 [通用滤波]
 *    ③ 呼吸检测类    → 见 [呼吸通道]
 *    ④ 显示绘图类    → 见 [显示配置]
 *    ⑤ 发烧判断类    → 见 [发烧判断]
 * ============================================================
 */

#ifndef CONFIG_H
#define CONFIG_H

// ======================== 引脚定义 ========================
#define PIN_MLX_SDA          A4
#define PIN_MLX_SCL          A5
#define PIN_BUZZER           8   // 有源蜂鸣器（高电平触发）

// ======================== 显示配置 ========================
#define SCREEN_WIDTH         128
#define SCREEN_HEIGHT        64
#define OLED_RESET           -1
#define SCREEN_ADDRESS       0x3C

// ======================== 温度通道 ========================
// ★ 工程约束条件
//   测温距离：1 - 3 cm（近距离紧贴）
//   环境条件：室内常温，避免太阳直射和大型热源
//   精度目标：±0.5°C（人体体温范围 36-39°C）
//
// ★ 校准公式：calibrated_temp = K * raw_temp + B
//   - K：线性度系数。MLX90614 在近距离精度好，K ≈ 1.0
//   - B：偏移系数。用单点法计算：B = actual_temp - raw_temp
//   
// ★ 单点校准方法（仅需一次）：
//   1. 用医用温度计测量参考物体的实际温度 actual
//   2. 记录 MLX90614 的原始读数 raw
//   3. 计算：B = actual - raw（K 保持 1.0）
//   4. 在 Config.h 中修改 TEMP_CALIB_B
//   5. 重新编译上传
//
// ★ 运行时调参接口：
//   temp_setCalib(K, B)    - 修改校准参数
//   temp_getCalib(&K, &B)  - 获取当前参数
#define TEMP_CALIB_K         1.0f    // 线性度系数（1-3cm 距离下无需修改）
#define TEMP_CALIB_B         2.8f   // 偏移系数（根据实测修改）

// 每次获取稳定值时，连续读取并取中值的样本数
#define TEMP_SAMPLE_COUNT    11

// 采样间隔（ms）
#define TEMP_SAMPLE_DELAY_MS 8

// 一阶低通滤波系数（0.0 ~ 1.0），越小越平滑，越大越快速
// 原0.15响应慢(~5s)，改0.4加快到~1-2s，同时保留平滑性
#define TEMP_LPF_ALPHA       0.4f

// 稳定体温更新间隔（ms）
#define TEMP_UPDATE_INTERVAL 500

// ======================== 呼吸通道 ========================
// 呼吸检测缓冲区大小
#define BREATH_BUFFER_SIZE   30

// 高通滤波系数（0.0 ~ 1.0），滤除直流分量
// 增大到0.25提高波形幅度和清晰度
#define BREATH_HPF_ALPHA     0.25f

// 波动幅度阈值 — 超过此值认为检测到呼吸信号
#define BREATH_SIGNAL_THRESH 0.03f

// 峰值检测差分阈值
#define BREATH_PEAK_DIFF     0.005f

// 波峰检测去抖时间（ms）：正常呼吸最快约 24 BPM → 间隔 2500ms
#define BREATH_REFRACTORY_MS 2500

// BPM 平滑窗口
#define BREATH_AVG_WINDOW    5

// 最大/最小有效 BPM
#define BREATH_BPM_MAX       30.0f
#define BREATH_BPM_MIN       5.0f

// 呼吸检测超时（ms）
#define BREATH_TIMEOUT_MS    5000

// ======================== 发烧判断 ========================
#define FEVER_HIGH           37.6f
#define FEVER_LOW            37.3f

// ======================== 绘图参数 ========================
// 注：GRAPH_X_STEP = 4，BREATH_BUFFER_SIZE = 30 -> 宽度 120 像素 <= 128
#define GRAPH_X_STEP         4
#define GRAPH_TEMP_SCALE     1.5f
#define GRAPH_BREATH_SCALE   50.0f   // 增大缩放倍数，波形更清晰
#define GRAPH_TEMP_Y         60
#define GRAPH_BREATH_Y       63

// ======================== 串口输出 ========================
#define SERIAL_BAUD          115200
#define SERIAL_PRINT_INTERVAL 50

#endif

