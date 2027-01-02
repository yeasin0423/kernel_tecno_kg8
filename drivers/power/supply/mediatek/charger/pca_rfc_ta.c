// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2023 Transsion Inc.
 *
 * Richtek/Transsion PCA RFC travel adapter driver for PE5.0 direct charging.
 */

#include <linux/device.h>
#include <linux/delay.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/power_supply.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <mt-plat/prop_chgalgo_class.h>
#include "rfc_ta.h"

struct pca_rfc_desc {
	bool support_cc;
	bool support_s65w;
	bool pwr_lmt;
	bool support_meas_cap;
	bool support_status;
	bool i2c_no_support_dma;
	u32 vta_step;
	u32 ita_step;
	u32 ita_gap_per_vstep;
	u32 ita_gap_cv_mode;
};

struct pca_rfc_info {
	struct device *dev;
	struct pca_rfc_desc *desc;
	struct prop_chgalgo_device *pca;
};

static bool pca_get_rfc_switch_status(void)
{
	struct power_supply *psy;
	union power_supply_propval val = { .intval = 0 };
	int ret;

	psy = power_supply_get_by_name("usb_switch");
	if (IS_ERR_OR_NULL(psy))
		return false;

	ret = power_supply_get_property(psy, POWER_SUPPLY_PROP_ONLINE, &val);
	power_supply_put(psy);
	return ret == 0 && val.intval != 0;
}

static bool pca_rfc_wait_switch_online(void)
{
	int i;

	/* usb_switch detection runs in a workqueue; give it a moment */
	for (i = 0; i < 6; i++) {
		if (pca_get_rfc_switch_status())
			return true;
		if (i < 5)
			msleep(50);
	}
	return false;
}

static int pca_rfc_authenticate_ta(struct prop_chgalgo_device *pca,
				   struct prop_chgalgo_ta_auth_data *data)
{
	struct pca_rfc_info *info = prop_chgalgo_get_drvdata(pca);
	u8 mfinfo[9] = { 0 };
	u8 fwcode[5] = { 0 };
	u32 vta_min = 0, vta_max = 0, ita_max = 0, pdp = 0, max_pwr_dur = 0;
	int ret;

	if (!info || !data)
		return -EINVAL;

	if (!pca_rfc_wait_switch_online())
		return -EINVAL;

	if (!rfc_ta_is_ready())
		return -ENODEV;

	ret = rfc_ta_get_mfinfo(mfinfo, 8);
	if (ret == 0 && memcmp(mfinfo, "ABCDIP33", 8) == 0) {
		ret = rfc_ta_set_voltage_current(5500, 2200);
		if (ret < 0)
			return -ENETUNREACH;
	} else {
		ret = rfc_ta_authentication();
		if (ret < 0)
			return -ENETUNREACH;
	}

	ret = rfc_ta_get_fwcode(fwcode, 4);
	if (ret < 0)
		return ret;
	ret = rfc_ta_get_min_voltage(&vta_min);
	if (ret < 0)
		return ret;
	ret = rfc_ta_get_max_voltage(&vta_max);
	if (ret < 0)
		return ret;
	ret = rfc_ta_get_max_current(&ita_max);
	if (ret < 0)
		return ret;
	ret = rfc_ta_get_power_limit(&pdp);
	if (ret < 0)
		return ret;
	ret = rfc_ta_get_max_power_duration(&max_pwr_dur);
	if (ret < 0)
		return ret;

	if (info->desc->support_s65w && vta_max <= 12000)
		return -ENETUNREACH;

	if (vta_min > data->vcap_min || vta_max < data->vcap_max ||
	    ita_max < data->icap_min)
		return -EINVAL;

	data->vta_min = vta_min;
	data->vta_max = vta_max;
	data->ita_max = ita_max;
	data->ita_min = 0;
	data->pwr_lmt = info->desc->pwr_lmt;
	data->pdp = (u8)pdp;
	data->support_meas_cap = info->desc->support_meas_cap;
	data->support_status = info->desc->support_status;
	data->support_cc = info->desc->support_cc;
	data->vta_step = info->desc->vta_step;
	data->ita_step = info->desc->ita_step;
	data->ita_gap_per_vstep = info->desc->ita_gap_per_vstep;

	dev_info(info->dev, "RFC auth ok: fw=%s V=[%u..%u] Imax=%u pdp=%uW dur=%us\n",
		 (char *)fwcode, vta_min, vta_max, ita_max, pdp,
		 max_pwr_dur);
	return 0;
}

static int pca_rfc_enable_charging(struct prop_chgalgo_device *pca, bool en,
				   u32 mV, u32 mA)
{
	int ret;

	if (!rfc_ta_is_ready())
		return -ENODEV;

	if (en) {
		ret = rfc_ta_set_voltage_current(mV, mA);
		if (ret < 0)
			return ret;
		ret = rfc_ta_set_output_control(1);
		if (ret < 0)
			PCA_DBG("set output ctrl 1 fail(%d), ignore\n", ret);
		return 0;
	}

	ret = rfc_ta_set_output_control(0);
	if (ret < 0)
		PCA_DBG("set output ctrl 0 fail(%d), ignore\n", ret);
	return 0;
}

static int pca_rfc_set_cap(struct prop_chgalgo_device *pca, u32 mV, u32 mA)
{
	if (!rfc_ta_is_ready())
		return -ENODEV;
	return rfc_ta_set_voltage_current(mV, mA);
}

static int pca_rfc_get_measure_cap(struct prop_chgalgo_device *pca, u32 *mV,
				   u32 *mA)
{
	if (!rfc_ta_is_ready())
		return -ENODEV;
	return rfc_ta_get_output_voltage_current(mV, mA);
}

static int pca_rfc_get_temperature(struct prop_chgalgo_device *pca, int *temp)
{
	u32 t = 0;
	int ret;

	if (!rfc_ta_is_ready())
		return -ENODEV;
	ret = rfc_ta_get_temp1(&t);
	if (ret < 0)
		return ret;
	*temp = (int)t;
	return 0;
}

static int pca_rfc_get_status(struct prop_chgalgo_device *pca,
			      struct prop_chgalgo_ta_status *ta_status)
{
	u32 status = 0, temp = 0;
	int ret;

	if (!rfc_ta_is_ready())
		return -ENODEV;

	ret = rfc_ta_get_status(&status);
	if (ret < 0)
		return ret;
	ret = rfc_ta_get_temp1(&temp);
	if (ret < 0)
		return ret;

	memset(ta_status, 0, sizeof(*ta_status));
	ta_status->temp1 = (int)temp;
	ta_status->present_input = 1;
	ta_status->ocp = !!(status & BIT(20));
	ta_status->otp = !!(status & (BIT(17) | BIT(18)));
	ta_status->ovp = !!(status & BIT(16));
	return 0;
}

static int pca_rfc_is_cc(struct prop_chgalgo_device *pca, bool *cc)
{
	u32 status = 0;
	int ret;

	if (!rfc_ta_is_ready())
		return -ENODEV;
	ret = rfc_ta_get_status(&status);
	if (ret < 0)
		return ret;
	*cc = !!(status & BIT(0));
	return 0;
}

static int pca_rfc_send_hardreset(struct prop_chgalgo_device *pca)
{
	if (!rfc_ta_is_ready())
		return -ENODEV;
	rfc_ta_enable_wdt(false);
	return rfc_ta_set_voltage_current(5300, 3000);
}

static int pca_rfc_enable_wdt(struct prop_chgalgo_device *pca, bool en)
{
	if (!rfc_ta_is_ready())
		return -ENODEV;
	return rfc_ta_enable_wdt(en);
}

static int pca_rfc_set_wdt(struct prop_chgalgo_device *pca, u32 ms)
{
	if (!rfc_ta_is_ready())
		return -ENODEV;
	return rfc_ta_set_wdt(ms);
}

static int pca_rfc_sync_vta(struct prop_chgalgo_device *pca, u32 vta)
{
	if (!rfc_ta_is_ready())
		return -ENODEV;
	return rfc_ta_set_voltage(vta);
}

static struct prop_chgalgo_ta_ops pca_rfc_ops = {
	.enable_charging = pca_rfc_enable_charging,
	.set_cap = pca_rfc_set_cap,
	.get_measure_cap = pca_rfc_get_measure_cap,
	.get_temperature = pca_rfc_get_temperature,
	.get_status = pca_rfc_get_status,
	.is_cc = pca_rfc_is_cc,
	.send_hardreset = pca_rfc_send_hardreset,
	.authenticate_ta = pca_rfc_authenticate_ta,
	.enable_wdt = pca_rfc_enable_wdt,
	.set_wdt = pca_rfc_set_wdt,
	.sync_vta = pca_rfc_sync_vta,
};
static SIMPLE_PCA_TA_DESC(pca_ta_rfc, pca_rfc_ops);

static void pca_rfc_parse_dt(struct pca_rfc_info *info, struct device_node *np)
{
	struct pca_rfc_desc *desc = info->desc;

	desc->vta_step = 20;
	desc->ita_step = 30;
	desc->ita_gap_per_vstep = 20;
	desc->ita_gap_cv_mode = 200;

	if (!np)
		return;

	desc->support_cc = of_property_read_bool(np, "support_cc");
	desc->support_s65w = of_property_read_bool(np, "support_s65w");
	desc->pwr_lmt = of_property_read_bool(np, "pwr_lmt");
	desc->support_meas_cap = of_property_read_bool(np, "support_meas_cap");
	desc->support_status = of_property_read_bool(np, "support_status");
	desc->i2c_no_support_dma = of_property_read_bool(np,
		"i2c_no_support_dma");
	of_property_read_u32(np, "vta_step", &desc->vta_step);
	of_property_read_u32(np, "ita_step", &desc->ita_step);
	of_property_read_u32(np, "ita_gap_per_vstep",
			     &desc->ita_gap_per_vstep);
	of_property_read_u32(np, "ita_gap_cv_mode", &desc->ita_gap_cv_mode);
}

static int pca_rfc_probe(struct platform_device *pdev)
{
	struct pca_rfc_info *info;

	info = devm_kzalloc(&pdev->dev, sizeof(*info), GFP_KERNEL);
	if (!info)
		return -ENOMEM;

	info->desc = devm_kzalloc(&pdev->dev, sizeof(*info->desc),
				  GFP_KERNEL);
	if (!info->desc)
		return -ENOMEM;

	info->dev = &pdev->dev;
	platform_set_drvdata(pdev, info);

	if (!rfc_ta_is_ready())
		return -EPROBE_DEFER;

	pca_rfc_parse_dt(info, pdev->dev.of_node);

	info->pca = prop_chgalgo_device_register(&pdev->dev, &pca_ta_rfc_desc,
						 info);
	if (IS_ERR_OR_NULL(info->pca)) {
		dev_err(info->dev, "register pca_rfc_ta fail\n");
		return IS_ERR(info->pca) ? PTR_ERR(info->pca) : -EINVAL;
	}

	dev_info(info->dev, "pca_rfc_ta registered successfully\n");
	return 0;
}

static int pca_rfc_remove(struct platform_device *pdev)
{
	struct pca_rfc_info *info = platform_get_drvdata(pdev);

	if (info && !IS_ERR_OR_NULL(info->pca))
		prop_chgalgo_device_unregister(info->pca);
	return 0;
}

static const struct of_device_id pca_rfc_of_match[] = {
	{ .compatible = "richtek,pca_rfc_ta" },
	{ .compatible = "transsion,pca_rfc_ta" },
	{ }
};
MODULE_DEVICE_TABLE(of, pca_rfc_of_match);

static struct platform_driver pca_rfc_driver = {
	.driver = {
		.name = "pca_rfc_ta",
		.of_match_table = pca_rfc_of_match,
	},
	.probe = pca_rfc_probe,
	.remove = pca_rfc_remove,
};

module_platform_driver(pca_rfc_driver);

MODULE_DESCRIPTION("Richtek/Transsion PCA RFC Adapter Driver");
MODULE_LICENSE("GPL");
