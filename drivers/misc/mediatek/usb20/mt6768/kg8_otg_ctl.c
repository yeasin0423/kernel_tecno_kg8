/*
 * KG8 USB OTG control sysfs node.
 *
 * The Phh Treble "USB OTG" Settings toggle runs
 *   OTG_PATH=$(find /sys/ -path *tran_battery/OTG_CTL)
 *   echo "$prop_value" > $OTG_PATH
 * when persist.sys.phh.transsion.usbotg changes.  The stock kernel has a
 * Transsion battery driver exposing that node; this port does not, so expose
 * the same node here and wire it to the MUSB host-mode gate.
 */
#include <linux/device.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/sysfs.h>
#include "mtk_musb.h"

static ssize_t OTG_CTL_show(struct device *dev,
			    struct device_attribute *attr, char *buf)
{
	return sprintf(buf, "%d\n", mt_usb_otg_host_allowed() ? 1 : 0);
}

static ssize_t OTG_CTL_store(struct device *dev,
			     struct device_attribute *attr,
			     const char *buf, size_t count)
{
	int val;

	if (kstrtoint(buf, 0, &val))
		return -EINVAL;

	mt_usb_otg_set_host_allowed(val != 0);
	return count;
}
static DEVICE_ATTR(OTG_CTL, 0664, OTG_CTL_show, OTG_CTL_store);

static int kg8_tran_battery_probe(struct platform_device *pdev)
{
	int ret;

	ret = sysfs_create_file(&pdev->dev.kobj, &dev_attr_OTG_CTL.attr);
	if (ret)
		dev_err(&pdev->dev, "failed to create OTG_CTL: %d\n", ret);
	return ret;
}

static int kg8_tran_battery_remove(struct platform_device *pdev)
{
	sysfs_remove_file(&pdev->dev.kobj, &dev_attr_OTG_CTL.attr);
	return 0;
}

static struct platform_driver kg8_tran_battery_driver = {
	.probe = kg8_tran_battery_probe,
	.remove = kg8_tran_battery_remove,
	.driver = {
		.name = "tran_battery",
		.owner = THIS_MODULE,
	},
};

static struct platform_device *kg8_tran_battery_dev;

static int __init kg8_otg_ctl_init(void)
{
	int ret;

	kg8_tran_battery_dev =
		platform_device_register_simple("tran_battery", -1, NULL, 0);
	if (IS_ERR(kg8_tran_battery_dev))
		return PTR_ERR(kg8_tran_battery_dev);

	ret = platform_driver_register(&kg8_tran_battery_driver);
	if (ret) {
		platform_device_unregister(kg8_tran_battery_dev);
		kg8_tran_battery_dev = NULL;
	}
	return ret;
}

static void __exit kg8_otg_ctl_exit(void)
{
	platform_driver_unregister(&kg8_tran_battery_driver);
	if (kg8_tran_battery_dev)
		platform_device_unregister(kg8_tran_battery_dev);
}

late_initcall(kg8_otg_ctl_init);
module_exit(kg8_otg_ctl_exit);
MODULE_LICENSE("GPL");
