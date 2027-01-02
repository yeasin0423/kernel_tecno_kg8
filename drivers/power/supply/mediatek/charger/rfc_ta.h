/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2023 Transsion Inc.
 */

#ifndef __RFC_TA_H__
#define __RFC_TA_H__

#include <linux/types.h>

bool rfc_ta_is_ready(void);
int rfc_ta_get_mfinfo(u8 *buf, u32 len);
int rfc_ta_get_fwcode(u8 *buf, u32 len);
int rfc_ta_get_min_voltage(u32 *mv);
int rfc_ta_get_max_voltage(u32 *mv);
int rfc_ta_get_max_current(u32 *ma);
int rfc_ta_get_power_limit(u32 *pwr_lmt);
int rfc_ta_get_max_power_duration(u32 *dur);
int rfc_ta_get_output_voltage_current(u32 *mv, u32 *ma);
int rfc_ta_get_status(u32 *status);
int rfc_ta_get_temp1(u32 *temp);
int rfc_ta_get_temp2(u32 *temp);
int rfc_ta_set_voltage_current(u32 mv, u32 ma);
int rfc_ta_set_voltage(u32 mv);
int rfc_ta_set_current(u32 ma);
int rfc_ta_enable_wdt(bool en);
int rfc_ta_set_wdt(u32 ms);
int rfc_ta_set_output_control(u32 ctrl);
int rfc_ta_authentication(void);

#endif /* __RFC_TA_H__ */
