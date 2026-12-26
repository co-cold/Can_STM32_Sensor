#ifndef __OBD2_PROTOCOL_H__
#define __OBD2_PROTOCOL_H__

/*
 * obd2_protocol.h — STM32 模拟器 与 i.MX6ULL 板端 共用的协议唯一真源
 * ==============================================================
 * 本文件在两侧各放一份，内容必须逐字节一致，修改时同步更新：
 *   STM32 : User/App/Inc/obd2_protocol.h
 *   板端  : dev/obd2_protocol.h
 *
 * 规范依据：
 *   ISO 15765-4   : CAN 上的 OBD 通信（11bit/29bit, 250k/500k）
 *   ISO 15765-2   : ISO-TP 传输层（SF/FF/CF/FC 四种 N_PCI 与流控）
 *   SAE J1979     : OBD-II 诊断服务与 PID（Mode 01 / 03 / 09）
 *   自定义车身帧  : 无标准 PID 的车身信号（0x360/0x361/0x362）
 *
 * 本项目实测配置：11-bit 标准帧，500 kbit/s，功能寻址 0x7DF，
 *                 物理响应 0x7E8，与 ISO 15765-4 11bit/500k 一致。
 */

#include <stdint.h>

/* ============================================================
 * 1. CAN 标识符
 * ============================================================ */
#define OBD2_ID_FUNC_REQUEST     0x7DFU  /* 功能寻址诊断请求（板端 → ECU） */
#define OBD2_ID_PHYS_REQ_MIN     0x7E0U  /* 物理寻址请求区间 */
#define OBD2_ID_PHYS_REQ_MAX     0x7E7U
#define OBD2_ID_RESP_MIN         0x7E8U  /* 诊断响应区间（ECU → 板端） */
#define OBD2_ID_RESP_MAX         0x7EFU
#define OBD2_ID_RESPONSE         0x7E8U  /* 本模拟器使用的响应地址 */
#define OBD2_ID_EXT_FUNC_REQ     0x18DB33F1U /* 29bit 功能寻址（探测用） */
#define OBD2_ID_EXT_RESP_BASE    0x18DAF100U /* 29bit 物理响应 18DAF1xx */

/* 自定义车身状态帧（100ms 周期广播） */
#define OBD2_ID_BODY_BASIC       0x360U
#define OBD2_ID_BODY_STATUS      0x361U
#define OBD2_ID_SCENARIO         0x362U

/* ============================================================
 * 2. ISO 15765-2 (ISO-TP) N_PCI 与流控
 * ============================================================ */
#define ISOTP_PCI_SF             0x0U  /* 单帧 Single Frame   */
#define ISOTP_PCI_FF             0x1U  /* 首帧 First Frame    */
#define ISOTP_PCI_CF             0x2U  /* 连续帧 Consecutive Frame */
#define ISOTP_PCI_FC             0x3U  /* 流控帧 Flow Control */

#define ISOTP_SF_DL_MAX          7U    /* SF 最多 7 字节数据（经典 CAN 8 字节） */
#define ISOTP_FF_DL_MAX          6U    /* FF 携带 6 字节数据 */
#define ISOTP_CF_DL_MAX          7U    /* CF 携带 7 字节数据 */
#define ISOTP_MSG_MAX            64U   /* 演示实现的最大重组长度 */

/* FC 流状态 (BS/STmin 编码在 data[1]/data[2]) */
#define ISOTP_FC_CTS             0x0U  /* Continue To Send，继续发送 */
#define ISOTP_FC_WAIT            0x1U
#define ISOTP_FC_OVERFLOW        0x2U
#define ISOTP_FC_BS              0U    /* Block Size = 0：不再等 FC */
#define ISOTP_FC_STMIN_MS        5U    /* 连续帧最小间隔 5ms（0x05 = 5ms） */
#define ISOTP_CF_SN_MASK         0x0FU /* CF 序号低 4 位，0~F 循环 */

/* N_PCI 提取宏 */
#define ISOTP_PCI_TYPE(d0)       (((d0) >> 4) & 0x0FU)
#define ISOTP_SF_DL(d0)          ((d0) & 0x0FU)
#define ISOTP_FF_DL(d0,d1)       ((((uint16_t)((d0) & 0x0FU)) << 8) | (d1))

/* ============================================================
 * 3. SAE J1979 诊断服务 / PID
 * ============================================================ */
#define OBD2_SVC_SHOW_DATA       0x01U /* Mode 01 当前动力系统数据 */
#define OBD2_SVC_SHOW_DTC        0x03U /* Mode 03 读取故障码 */
#define OBD2_SVC_VEHICLE_INFO    0x09U /* Mode 09 车辆信息（VIN 走多帧） */
#define OBD2_RESP_SHOW_DATA      0x41U
#define OBD2_RESP_SHOW_DTC       0x43U
#define OBD2_RESP_VEHICLE_INFO   0x49U
#define OBD2_NRC_SERVICE         0x7FU /* 否定响应服务号 */
#define OBD2_NRC_SUBFUNC_NOTSUP  0x12U /* 不支持该子功能/PID */

#define OBD2_PID_ENGINE_LOAD     0x04U
#define OBD2_PID_COOLANT_TEMP    0x05U
#define OBD2_PID_ENGINE_RPM      0x0CU
#define OBD2_PID_VEHICLE_SPEED   0x0DU
#define OBD2_PID_THROTTLE_POS    0x11U
#define OBD2_PID_VIN             0x02U /* Mode 09 PID 02：VIN，17 字节 → 多帧 */

/* ============================================================
 * 4. 自定义车身帧字段定义（两侧严格一致）
 * ============================================================ */
/*
 * 0x360 BODY_BASIC  (DLC=3)
 *   D0 gear      : 0=P 1=R 2=N 3=1挡 4=D
 *   D1 brake     : 0=松开 1=踩下
 *   D2 handbrake : 0=放下 1=拉起
 *
 * 0x361 BODY_STATUS (DLC=3)
 *   D0 seatbelt    : 0=未系 1=已系
 *   D1 door_closed : 0=车门开 1=车门关好   <-- 两侧统一语义（历史冲突点）
 *   D2 turn_left   : 0=关 1=左转向灯开
 *
 * 0x362 SCENARIO  (DLC=6, 100ms 周期)
 *   D0 scenario       : 0=无 1=PASS(合格) 2=VIOLATION(违规)
 *   D1 phase          : 当前剧本阶段号（0..phase_count-1）
 *   D2 done           : 0=进行中 1=剧本单次跑完（板端据此结束训练并落库）
 *   D3 phase_count    : 剧本总阶段数
 *   D4 violation_mask : 违规位图（见下），用于答辩对照
 *   D5 reserved       : 0
 */
#define OBD2_GEAR_P              0U
#define OBD2_GEAR_R              1U
#define OBD2_GEAR_N              2U
#define OBD2_GEAR_D1             3U
#define OBD2_GEAR_D              4U

#define OBD2_DOOR_OPEN           0U
#define OBD2_DOOR_CLOSED         1U

#define OBD2_SCENE_NONE          0U
#define OBD2_SCENE_PASS          1U
#define OBD2_SCENE_VIOLATION     2U

/* 0x362.D4 违规位图：按扣分规则 R01/R02/R10/R11/R12/R13/R15/R16 反推 */
#define OBD2_VB_NO_SEATBELT      0x01U /* R01 */
#define OBD2_VB_DOOR_OPEN        0x02U /* R02 */
#define OBD2_VB_NO_HANDBRAKE     0x04U /* R10 */
#define OBD2_VB_NO_TURN_SIGNAL   0x08U /* R11 */
#define OBD2_VB_SIGNAL_SHORT     0x10U /* R12 */
#define OBD2_VB_ENGINE_STALL     0x20U /* R13 */
#define OBD2_VB_GEAR_NEUTRAL     0x40U /* R15 */
#define OBD2_VB_GEAR_WRONG       0x80U /* R16 */

/* ============================================================
 * 5. ISO 15765-4 协议探测结果
 * ============================================================ */
#define OBD2_PROTO_UNKNOWN       0U
#define OBD2_PROTO_ISO15765_11B_500K 1U
#define OBD2_PROTO_ISO15765_11B_250K 2U
#define OBD2_PROTO_ISO15765_29B_500K 3U
#define OBD2_PROTO_ISO15765_29B_250K 4U

#endif /* __OBD2_PROTOCOL_H__ */
