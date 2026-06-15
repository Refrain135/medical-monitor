/**
 * ============================================================
 *  MedicalMonitor.ino  —  主程序入口
 *  功能：基于 MLX90614 的人体温度监测 + 呼吸频率估算
 *  架构：双通道处理（温度通道 + 呼吸通道）
 *  调参：所有可调参数集中在 Config.h
 * ============================================================
 *  文件结构：
 *    MedicalMonitor.ino  —  setup() / loop() 主流程
 *    Config.h            —  ★ 集中参数配置（调参入口）
 *    Temperature.ino     —  温度处理模块
 *    BreathDetect.ino    —  呼吸检测模块
 *    DisplayUI.ino       —  OLED 显示模块
 *    FilterUtils.h       —  滤波工具函数
 * ============================================================
 */

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_MLX90614.h>
#include "Config.h"
#include "FilterUtils.h"

// ======================== 全局对象 ========================
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);
Adafruit_MLX90614 mlx = Adafruit_MLX90614();

// ======================== 全局变量（模块间共享） ========================
// --- 温度通道输出 ---
float g_rawTemp      = 0.0f;    // 最新原始温度（未校准）
float g_stableTemp   = 0.0f;    // 当前稳定体温
bool  g_feverState   = false;   // 发烧状态

// --- 呼吸通道输出 ---
float g_bpm          = 0.0f;    // 当前呼吸频率
bool  g_breathValid  = false;   // 呼吸信号是否有效

// --- 环形缓冲区（供显示模块绘制曲线） ---
float g_tempBuf[BREATH_BUFFER_SIZE];     // 温度曲线数据
float g_breathBuf[BREATH_BUFFER_SIZE];   // 呼吸波形数据
int   g_bufIdx = 0;                      // 当前写入位置
int   g_bufIdxSnapshot = 0;              // 缓冲区索引快照（避免竞态条件）

// ======================== 模块初始化 ========================
void setup()
{
    Serial.begin(SERIAL_BAUD);

    // --- 蜂鸣器 ---
    pinMode(PIN_BUZZER, OUTPUT);
    digitalWrite(PIN_BUZZER, LOW);  // 初始化为低电平（不报警）

    // --- OLED ---
    if (!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS))
    {
        Serial.println(F("OLED init failed!"));
        while (1);
    }
    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);

    // --- MLX90614 ---
    if (!mlx.begin())
    {
        Serial.println(F("MLX90614 init failed!"));
        while (1);
    }

    // --- 模块初始化 ---
    temp_init();
    breath_init();

    // 清空缓冲区
    for (int i = 0; i < BREATH_BUFFER_SIZE; i++)
    {
        g_tempBuf[i]   = 0.0f;
        g_breathBuf[i] = 0.0f;
    }

    Serial.println(F("=== Medical Monitor Ready ==="));
    Serial.println(F("Commands: CALIB:<temp>, INFO, SET:<K>:<B>, HELP"));
    Serial.println(F("CSV:raw_temp,calib_temp,bpm,waveform,breath_valid,fever"));
}

// ======================== 串口命令处理（非阻塞） ========================
void calib_processSerialCmd()
{
    // 非阻塞检查串口缓冲区
    if (!Serial.available())
        return;  // 无数据，立即返回

    String cmd = Serial.readStringUntil('\n');
    cmd.trim();

    // 空命令
    if (cmd.length() == 0)
        return;

    // 命令1：CALIB:<temp> — 单点校准
    // 用法：CALIB:37.5 (输入医用温度计读数)
    if (cmd.startsWith(F("CALIB:")))
    {
        float actualTemp = cmd.substring(6).toFloat();
        if (actualTemp > 30.0f && actualTemp < 42.0f)
        {
            float B = actualTemp - g_stableTemp;
            temp_setCalib(1.0f, B);
            Serial.print(F("Calibrated: B="));
            Serial.println(B, 2);
        }
        else
        {
            Serial.println(F("Invalid temp! Range: 30-42°C"));
        }
        return;
    }

    // 命令2：SET:<K>:<B> — 直接设置校准参数
    // 用法：SET:1.0:3.5
    if (cmd.startsWith(F("SET:")))
    {
        int colonIdx = cmd.indexOf(':', 4);
        if (colonIdx > 0)
        {
            float K = cmd.substring(4, colonIdx).toFloat();
            float B = cmd.substring(colonIdx + 1).toFloat();
            temp_setCalib(K, B);
            Serial.print(F("Set: K="));
            Serial.print(K, 2);
            Serial.print(F(" B="));
            Serial.println(B, 2);
        }
        else
        {
            Serial.println(F("Invalid format! Use: SET:K:B"));
        }
        return;
    }

    // 命令3：INFO — 显示当前参数
    if (cmd == F("INFO"))
    {
        float K, B;
        temp_getCalib(&K, &B);
        Serial.print(F("Current Calib: K="));
        Serial.print(K, 2);
        Serial.print(F(" B="));
        Serial.println(B, 2);
        Serial.print(F("Stable Temp: "));
        Serial.print(g_stableTemp, 1);
        Serial.print(F("°C, BPM: "));
        Serial.println(g_bpm, 1);
        return;
    }

    // 命令4：HELP — 显示帮助
    if (cmd == F("HELP"))
    {
        Serial.println(F("=== Commands ==="));
        Serial.println(F("CALIB:<temp>  - Single-point calibration"));
        Serial.println(F("SET:K:B       - Set calibration params"));
        Serial.println(F("INFO          - Show current params"));
        Serial.println(F("HELP          - Show this help"));
        return;
    }

    // 未知命令
    Serial.println(F("Unknown command. Type HELP for usage."));
}

// ======================== 主循环 ========================
void loop()
{
    // 0. 处理串口校准命令（快速返回，不阻塞）
    calib_processSerialCmd();

    // 1. 采集原始温度
    float rawTemp = mlx.readObjectTempC();
    g_rawTemp = rawTemp;

    // 2. 温度通道处理
    temp_process(rawTemp);

    // 3. 呼吸通道处理（使用原始温度数据中的波动）
    breath_process(rawTemp);

    // 4. 更新环形缓冲区（供绘图）
    //    使用快照机制避免显示模块读取时竞态条件
    g_tempBuf[g_bufIdx]   = g_stableTemp;
    g_breathBuf[g_bufIdx] = breath_getWaveform();
    g_bufIdxSnapshot = g_bufIdx;  // 保存快照供 UI 使用
    g_bufIdx = (g_bufIdx + 1) % BREATH_BUFFER_SIZE;

    // 5. 发烧报警控制
    digitalWrite(PIN_BUZZER, g_feverState ? HIGH : LOW);

    // 6. 更新显示
    ui_update();

    // 7. 串口输出 — CSV 格式供上位机绘图
    //    列：raw_temp,calib_temp,bpm,waveform,breath_valid,fever
    static unsigned long lastPrint = 0;
    unsigned long now = millis();
    if (now - lastPrint >= SERIAL_PRINT_INTERVAL)
    {
        Serial.print(g_rawTemp, 2);
        Serial.print(',');
        Serial.print(g_stableTemp, 2);
        Serial.print(',');
        Serial.print(g_bpm, 1);
        Serial.print(',');
        Serial.print(breath_getWaveform(), 4);
        Serial.print(',');
        Serial.print(g_breathValid ? 1 : 0);
        Serial.print(',');
        Serial.println(g_feverState ? 1 : 0);
        lastPrint = now;
    }

    delay(TEMP_SAMPLE_DELAY_MS);
}

