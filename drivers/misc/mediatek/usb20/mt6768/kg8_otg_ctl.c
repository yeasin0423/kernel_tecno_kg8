/*
 * KG8 USB OTG control sysfs node.
 *
 * The Phh Treble "USB OTG" Settings toggle runs
 *   OTG_PATH=$(find /sys/ -path *tran_battery/OTG_CTL)
 *   echo "$prop_value" > $OTG_PATH
 * when persist.sys.phh.transsion.usbotg changes.  The stock kernel has a
 * Transsion battery driver exposing that node; this port does not, so expose
 * the same node here and wire it to the MUSB host-mode gate.
 *
 * The KG8 device tree already contains a "tran_battery" platform device
 * (compatible "tran,chg_fun"), so /sys/devices/platform/tran_battery exists
 * from early boot with no driver bound to it.  Registering a second
 * platform_device with the same name fails with -EEXIST, which is why the
 * node never appeared in earlier builds: attach to the existing device
 * instead, and only create one ourselves if the DT node is missing.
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

	pr_info("kg8: OTG_CTL set to %d\n", val);
	mt_usb_otg_set_host_allowed(val != 0);
	return count;
}
static DEVICE_ATTR(OTG_CTL, 0664, OTG_CTL_show, OTG_CTL_store);

static struct device *kg8_otg_dev;
static struct platform_device *kg8_tran_battery_dev;

static int kg8_otg_ctl_attach(struct device *dev)
{
	int ret;

	ret = sysfs_create_file(&dev->kobj, &dev_attr_OTG_CTL.attr);
	if (ret)
		dev_err(dev, "failed to create OTG_CTL: %d\n", ret);
	else
		dev_info(dev, "kg8: OTG_CTL ready\n");
	return ret;
}

static int __init kg8_otg_ctl_init(void)
{
	struct device *dev;
	int ret;

	/*
	 * The DT "tran_battery" device (compatible "tran,chg_fun") is
	 * instantiated at boot without a driver.  Use it if it is there.
	 */
	dev = bus_find_device_by_name(&platform_bus_type, NULL, "tran_battery");
	if (dev) {
		kg8_otg_dev = dev;
		return kg8_otg_ctl_attach(dev);
	}

	kg8_tran_battery_dev =
		platform_device_register_simple("tran_battery", -1, NULL, 0);
	if (IS_ERR(kg8_tran_battery_dev)) {
		ret = PTR_ERR(kg8_tran_battery_dev);
		kg8_tran_battery_dev = NULL;
		pr_err("kg8: failed to register tran_battery device: %d\n", ret);
		return ret;
	}
	return kg8_otg_ctl_attach(&kg8_tran_battery_dev->dev);
}

static void __exit kg8_otg_ctl_exit(void)
{
	if (kg8_otg_dev) {
		sysfs_remove_file(&kg8_otg_dev->kobj,
				  &dev_attr_OTG_CTL.attr);
		put_device(kg8_otg_dev);
		kg8_otg_dev = NULL;
	}
	if (kg8_tran_battery_dev) {
		sysfs_remove_file(&kg8_tran_battery_dev->dev.kobj,
				  &dev_attr_OTG_CTL.attr);
		platform_device_unregister(kg8_tran_battery_dev);
		kg8_tran_battery_dev = NULL;
	}
}

late_initcall(kg8_otg_ctl_init);
module_exit(kg8_otg_ctl_exit);
MODULE_LICENSE("GPL");
