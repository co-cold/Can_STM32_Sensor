#include "app_hmi.h"
#include "app_obd2.h"
#include "obd2_protocol.h"
#include "svc_interface.h"
#include "svc_oled.h"
#include <stdio.h>

/* ==================== 菜单项定义 ==================== */
typedef enum {
    ITEM_MODE = 0,      /* 自动/手动 */
    ITEM_SCENE,         /* 场景 A(合格) / B(违规) —— 两套激励数据 */
    ITEM_PAUSE,         /* 运行/暂停 */
    ITEM_RESET,         /* 复位当前场景 */
    ITEM_SPEED,         /* 手动车速 */
    ITEM_THROTTLE,      /* 手动节气门 */
    ITEM_GEAR,          /* 档位 */
    ITEM_HANDBRAKE,     /* 手刹 */
    ITEM_BRAKE,         /* 刹车 */
    ITEM_LEFTTURN,      /* 左转向灯 */
    ITEM_SEATBELT,      /* 安全带 */
    ITEM_DOOR,          /* 车门（关好/打开） */
    ITEM_DTC,           /* 故障码 */
    ITEM_COUNT
} menu_item_t;

/* OLED 每页 8 像素高，共 8 页：页0=标题，页1-7=菜单行 */
#define HMI_VISIBLE_ROWS  7

typedef enum {
    HMI_NAV = 0,
    HMI_ADJUST,
} hmi_state_t;

static svc_oled_t  hmi_oled;
static uint8_t     oled_inited = 0;
static int         g_idx    = 0;
static int         g_off    = 0;
static hmi_state_t g_state  = HMI_NAV;
static uint8_t     g_adj    = ITEM_SPEED;
static uint16_t    g_last_cnt = 0;

static const char *gear_name(uint8_t g)
{
    switch (g) {
        case OBD2_GEAR_P:  return "P";
        case OBD2_GEAR_R:  return "R";
        case OBD2_GEAR_N:  return "N";
        case OBD2_GEAR_D1: return "1";
        case OBD2_GEAR_D:  return "D";
        default:           return "P";
    }
}

static void ClampOffset(void)
{
    if (g_idx < g_off) g_off = g_idx;
    if (g_idx >= g_off + HMI_VISIBLE_ROWS) g_off = g_idx - HMI_VISIBLE_ROWS + 1;
}

static void BuildLine(int idx, char *buf, size_t sz)
{
    obd2_vehicle_t v;
    const char *cur = (idx == g_idx) ? ">" : " ";
    const char *ON  = "ON", *OFF = "OFF";

    Obd2_GetVehicleState(&v);

    switch (idx) {
    case ITEM_MODE:
        snprintf(buf, sz, "%sMODE:%s", cur, Obd2_GetMode()==OBD2_MODE_AUTO ? "AUTO" : "MANU");
        break;
    case ITEM_SCENE:
        snprintf(buf, sz, "%sSCENE:%s", cur,
            Obd2_GetScenario()==OBD2_SCENE_PASS ? "A_PASS" : "B_VIOL");
        break;
    case ITEM_PAUSE:
        snprintf(buf, sz, "%sPAUSE:%s", cur, Obd2_IsPaused() ? "PAUS" : "RUN ");
        break;
    case ITEM_RESET:
        snprintf(buf, sz, "%sRESET", cur);
        break;
    case ITEM_SPEED:
        snprintf(buf, sz, "%sSPEED:%3u", cur, (unsigned)v.speed);
        break;
    case ITEM_THROTTLE:
        snprintf(buf, sz, "%sTHROT:%3u", cur, (unsigned)v.throttle);
        break;
    case ITEM_GEAR:
        snprintf(buf, sz, "%sGEAR :%s", cur, gear_name(v.gear));
        break;
    case ITEM_HANDBRAKE:
        snprintf(buf, sz, "%sHBRAK:%s", cur, v.handbrake ? ON : OFF);
        break;
    case ITEM_BRAKE:
        snprintf(buf, sz, "%sBRAKE:%s", cur, v.brake ? ON : OFF);
        break;
    case ITEM_LEFTTURN:
        snprintf(buf, sz, "%sTURN :%s", cur, v.left_turn ? ON : OFF);
        break;
    case ITEM_SEATBELT:
        snprintf(buf, sz, "%sBELT :%s", cur, v.seatbelt ? ON : OFF);
        break;
    case ITEM_DOOR:
        snprintf(buf, sz, "%sDOOR :%s", cur, v.door_closed ? "CLS" : "OPN");
        break;
    case ITEM_DTC:
        snprintf(buf, sz, "%sDTC  :%s", cur, v.dtc_present ? ON : OFF);
        break;
    default:
        buf[0] = 0;
        break;
    }
}

static void Hmi_Render(void)
{
    char buf[20];
    char title[20];
    int row, idx;

    Svc_Oled_Clear(&hmi_oled);

    /* 标题行：场景 + 阶段进度 + 完成标志，答辩时 OLED 直接当证据 */
    snprintf(title, sizeof(title), "%s %u/%u%s",
        Obd2_GetScenario()==OBD2_SCENE_PASS ? "A_PASS" : "B_VIOL",
        (unsigned)(Obd2_GetPhase() + 1U),
        (unsigned)Obd2_GetPhaseCount(),
        Obd2_IsScenarioDone() ? " DONE" : "");
    Svc_Oled_ShowString(&hmi_oled, 0, 0, title);

    for (row = 0; row < HMI_VISIBLE_ROWS; row++) {
        idx = g_off + row;
        if (idx >= ITEM_COUNT) break;
        BuildLine(idx, buf, sizeof(buf));
        Svc_Oled_ShowString(&hmi_oled, 0, row + 1, buf);
    }

    Svc_Oled_Refresh(&hmi_oled);
}

static void ActivateItem(int idx)
{
    obd2_vehicle_t v;

    switch (idx) {
    case ITEM_MODE:
        Obd2_SetMode(Obd2_GetMode() == OBD2_MODE_AUTO ? OBD2_MODE_MANUAL : OBD2_MODE_AUTO);
        break;
    case ITEM_SCENE: {
        /* 切场景 = 换一套激励数据，并从头单次运行 */
        uint8_t next = (Obd2_GetScenario() == OBD2_SCENE_PASS)
                     ? OBD2_SCENE_VIOLATION_IDX : OBD2_SCENE_PASS_IDX;
        Obd2_SetScenario(next);
        break;
    }
    case ITEM_PAUSE:
        Obd2_Pause(!Obd2_IsPaused());
        break;
    case ITEM_RESET:
        Obd2_ResetScenario();
        break;
    case ITEM_SPEED:
    case ITEM_THROTTLE:
        g_adj = (uint8_t)idx;
        g_state = HMI_ADJUST;
        break;
    case ITEM_GEAR: {
        Obd2_GetVehicleState(&v);
        uint8_t g = (v.gear == OBD2_GEAR_D) ? OBD2_GEAR_P : (uint8_t)(v.gear + 1);
        Obd2_SetGear(g);
        break;
    }
    case ITEM_HANDBRAKE: Obd2_GetVehicleState(&v); Obd2_SetHandbrake(!v.handbrake); break;
    case ITEM_BRAKE:     Obd2_GetVehicleState(&v); Obd2_SetBrake(!v.brake);     break;
    case ITEM_LEFTTURN:  Obd2_GetVehicleState(&v); Obd2_SetLeftTurn(!v.left_turn); break;
    case ITEM_SEATBELT:  Obd2_GetVehicleState(&v); Obd2_SetSeatbelt(!v.seatbelt); break;
    case ITEM_DOOR:      Obd2_GetVehicleState(&v); Obd2_SetDoorClosed(!v.door_closed); break;
    case ITEM_DTC:       Obd2_GetVehicleState(&v); Obd2_SetDtc(!v.dtc_present);  break;
    default: break;
    }
}

void App_Hmi_Task(void *argument)
{
    obd2_vehicle_t v;
    int16_t delta;
    key_event_t key;

    (void)argument;
    if (!oled_inited) {
        Svc_Oled_Init(&hmi_oled);
        oled_inited = 1;
    }

    g_idx = 0; g_off = 0; g_state = HMI_NAV;
    g_last_cnt = (uint16_t)svc_interface.encoder.GetData().count;

    Svc_Uart_Printf(&svc_interface.uart, "[HMI] 菜单任务启动（含 SCENE 场景切换）\r\n");

    while (1)
    {
        delta = (int16_t)(svc_interface.encoder.GetData().count - (int16_t)g_last_cnt);
        g_last_cnt = (uint16_t)svc_interface.encoder.GetData().count;
        key = svc_interface.key.Scan();

        if (g_state == HMI_ADJUST)
        {
            if (delta != 0) {
                Obd2_GetVehicleState(&v);
                if (g_adj == ITEM_SPEED) {
                    int s = (int)v.speed + ((delta > 0) ? 1 : -1);
                    if (s < 0) s = 0; if (s > 80) s = 80;
                    Obd2_SetSpeed((uint8_t)s);
                } else if (g_adj == ITEM_THROTTLE) {
                    int t = (int)v.throttle + ((delta > 0) ? 5 : -5);
                    if (t < 0) t = 0; if (t > 100) t = 100;
                    Obd2_SetThrottle((uint8_t)t);
                }
            }
            if (key == KEY_EVENT_SW_SHORT || key == KEY_EVENT_SW_LONG ||
                key == KEY_EVENT_START || key == KEY_EVENT_RESET) {
                g_state = HMI_NAV;
            }
        }
        else
        {
            if (delta != 0) {
                g_idx += (delta > 0) ? 1 : -1;
                if (g_idx < 0) g_idx = 0;
                if (g_idx >= ITEM_COUNT) g_idx = ITEM_COUNT - 1;
                ClampOffset();
            }
            switch (key) {
            case KEY_EVENT_START:   Obd2_Pause(!Obd2_IsPaused()); break;
            case KEY_EVENT_RESET:   Obd2_ResetScenario(); break;
            case KEY_EVENT_SW_SHORT: ActivateItem(g_idx); break;
            case KEY_EVENT_SW_LONG:  g_idx = 0; g_off = 0; break;
            default: break;
            }
        }

        Hmi_Render();
        osDelay(50);
    }
}
