#include <reg52.h>

typedef unsigned char u8;
typedef unsigned int  u16;

/* ================= 引脚定义（与 Proteus 原理图严格对应） ================= */
/* P0 口：两块共阳极二位数码管共用 8 位段选 SEG_A ~ SEG_DP（低电平点亮段） */
#define SEG_PORT P0

/* P2.0 ~ P2.3：两块二位数码管位选（共阳极，高电平 1 选通） */
sbit DIG_NS1 = P2^0;   /* 上下（南北）方向十位 */
sbit DIG_NS2 = P2^1;   /* 上下（南北）方向个位 */
sbit DIG_EW1 = P2^2;   /* 左右（东西）方向十位 */
sbit DIG_EW2 = P2^3;   /* 左右（东西）方向个位 */

/* P1.0 ~ P1.5：十字路口四个方向红黄绿 LED（低电平 0 点亮） */
sbit NS_R = P1^0;      /* 上下（南北）红灯 */
sbit NS_Y = P1^1;      /* 上下（南北）黄灯 */
sbit NS_G = P1^2;      /* 上下（南北）绿灯 */
sbit EW_R = P1^3;      /* 左右（东西）红灯 */
sbit EW_Y = P1^4;      /* 左右（东西）黄灯 */
sbit EW_G = P1^5;      /* 左右（东西）绿灯 */

/* ================= 时间参数配置（单位：秒） ================= */
#define RED_TIME     20                      /* 红灯时长 20s */
#define GREEN_TIME   15                      /* 绿灯时长 15s */
#define YELLOW_TIME  (RED_TIME - GREEN_TIME) /* 黄灯闪烁时长 5s */

/* 共阳极数码管 0~9 段码表（P0.0=A ~ P0.6=G, P0.7=DP, 0亮1灭） */
code u8 SEG_CODE[10] = {
    0xC0, /* 0 */
    0xF9, /* 1 */
    0xA4, /* 2 */
    0xB0, /* 3 */
    0x99, /* 4 */
    0x92, /* 5 */
    0x82, /* 6 */
    0xF8, /* 7 */
    0x80, /* 8 */
    0x90  /* 9 */
};

/* ================= 运行状态与显示缓存 ================= */
/*
 * 状态机（总周期 40s）：
 *   0: 上下绿灯 15s (15->01)，左右红灯前 15s (20->06)
 *   1: 上下黄灯闪烁 5s (05->01)，左右红灯后 5s (05->01)
 *   2: 上下红灯前 15s (20->06)，左右绿灯 15s (15->01)
 *   3: 上下红灯后 5s (05->01)，左右黄灯闪烁 5s (05->01)
 */
u8 g_state   = 0;
u8 g_ns_time = GREEN_TIME;
u8 g_ew_time = RED_TIME;

volatile u8  g_disp_buf[4] = {0xFF, 0xFF, 0xFF, 0xFF};
volatile u16 g_tick_2ms    = 0;
volatile bit g_blink_on    = 1;
volatile bit g_sec_flag    = 0;
volatile bit g_led_flag    = 0;

u8 g_scan_idx = 0;

/* 刷新 4 位数码管显示缓存 */
void Update_Display_Buffer(void)
{
    g_disp_buf[0] = SEG_CODE[g_ns_time / 10];
    g_disp_buf[1] = SEG_CODE[g_ns_time % 10];
    g_disp_buf[2] = SEG_CODE[g_ew_time / 10];
    g_disp_buf[3] = SEG_CODE[g_ew_time % 10];
}

/* 根据当前状态和闪烁标志刷新四个方向 LED */
void Update_Traffic_Lights(void)
{
    /* 先全灭（低电平点亮） */
    NS_R = 1; NS_Y = 1; NS_G = 1;
    EW_R = 1; EW_Y = 1; EW_G = 1;

    switch (g_state)
    {
        case 0: /* 上下绿灯，左右红灯 */
            NS_G = 0;
            EW_R = 0;
            break;

        case 1: /* 上下黄灯闪烁，左右红灯 */
            NS_Y = g_blink_on ? 0 : 1;
            EW_R = 0;
            break;

        case 2: /* 上下红灯，左右绿灯 */
            NS_R = 0;
            EW_G = 0;
            break;

        case 3: /* 上下红灯，左右黄灯闪烁 */
            NS_R = 0;
            EW_Y = g_blink_on ? 0 : 1;
            break;
    }
}

/* 1 秒倒计时与红绿黄状态切换 */
void Traffic_Step_1s(void)
{
    g_ns_time--;
    g_ew_time--;

    switch (g_state)
    {
        case 0: /* 上下绿灯 15s 结束 -> 上下黄灯闪烁 5s */
            if (g_ns_time == 0)
            {
                g_state   = 1;
                g_ns_time = YELLOW_TIME;
                g_ew_time = YELLOW_TIME;
            }
            break;

        case 1: /* 上下黄灯 5s 结束 -> 上下红灯 20s，左右绿灯 15s */
            if (g_ns_time == 0)
            {
                g_state   = 2;
                g_ns_time = RED_TIME;
                g_ew_time = GREEN_TIME;
            }
            break;

        case 2: /* 左右绿灯 15s 结束 -> 左右黄灯闪烁 5s */
            if (g_ew_time == 0)
            {
                g_state   = 3;
                g_ns_time = YELLOW_TIME;
                g_ew_time = YELLOW_TIME;
            }
            break;

        case 3: /* 左右黄灯 5s 结束 -> 回到上下绿灯 15s，左右红灯 20s */
            if (g_ew_time == 0)
            {
                g_state   = 0;
                g_ns_time = GREEN_TIME;
                g_ew_time = RED_TIME;
            }
            break;
    }

    Update_Display_Buffer();
    Update_Traffic_Lights();
}

/* 定时器 0 初始化：11.0592MHz 晶振，模式 1（16位），定时 2ms */
void Timer0_Init(void)
{
    TMOD &= 0xF0;
    TMOD |= 0x01;   /* Timer0 模式 1：16 位定时器 */
    TH0 = 0xF8;     /* 65536 - 1843 = 63693 (0xF8CD) -> 2.000ms */
    TL0 = 0xCD;
    TF0 = 0;
    ET0 = 1;        /* 允许 Timer0 中断 */
    EA  = 1;        /* 开启总中断 */
    TR0 = 1;        /* 启动 Timer0 */
}

/* 定时器 0 中断服务函数（每 2ms 触发一次） */
void Timer0_ISR(void) interrupt 1
{
    TH0 = 0xF8;
    TL0 = 0xCD;

    /* 1. 动态扫描 4 位数码管（先消隐后选通，避免重影） */
    P2 &= 0xF0;
    SEG_PORT = 0xFF;

    SEG_PORT = g_disp_buf[g_scan_idx];
    switch (g_scan_idx)
    {
        case 0: DIG_NS1 = 1; break;
        case 1: DIG_NS2 = 1; break;
        case 2: DIG_EW1 = 1; break;
        case 3: DIG_EW2 = 1; break;
    }
    if (++g_scan_idx >= 4)
    {
        g_scan_idx = 0;
    }

    /* 2. 0.5s 黄灯闪烁与 1.0s 倒计时节拍 */
    g_tick_2ms++;
    if (g_tick_2ms == 250)        /* 0.5s：黄灯闪烁熄灭半周期 */
    {
        g_blink_on = 0;
        g_led_flag = 1;
    }
    else if (g_tick_2ms >= 500)   /* 1.0s：黄灯点亮半周期 + 倒计时更新 */
    {
        g_tick_2ms = 0;
        g_blink_on = 1;
        g_sec_flag = 1;
    }
}

void main(void)
{
    /* 初始化 IO 状态 */
    SEG_PORT = 0xFF;
    P2 &= 0xF0;

    Update_Display_Buffer();
    Update_Traffic_Lights();
    Timer0_Init();

    while (1)
    {
        if (g_sec_flag)
        {
            g_sec_flag = 0;
            g_led_flag = 0;
            Traffic_Step_1s();
        }
        else if (g_led_flag)
        {
            g_led_flag = 0;
            Update_Traffic_Lights();
        }
    }
}