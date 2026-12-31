// SPDX-License-Identifier: GPL-2.0
/*
 * Silead fingerprint HAL compatibility layer for the Transsion tran_fp driver.
 *
 * Provides:
 *   /dev/silead_fp : 's' magic ioctl channel used by
 *                    vendor.silead.hardware.fingerprintext@1.0-service
 *   /dev/spidev0.0 : spidev compatible SPI channel bound to the tran_fp
 *                    spi_device, because CONFIG_SPI_SPIDEV is not enabled
 *                    and the spi0 cs0 device belongs to this driver.
 */

#include <linux/module.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/uaccess.h>
#include <linux/compat.h>
#include <linux/poll.h>
#include <linux/completion.h>
#include <linux/wait.h>
#include <linux/slab.h>
#include <linux/delay.h>
#include <linux/spi/spi.h>
#include <linux/spi/spidev.h>
#include <linux/platform_data/spi-mt65xx.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/gpio.h>
#include <linux/input.h>
#include <linux/netlink.h>
#include <linux/string.h>
#ifdef CONFIG_PM_SLEEP
#include <linux/pm_wakeup.h>
#endif

#include "tran_fp_main.h"
#include "tran_fp_silead.h"

#define SIFP_VER_STR		"v0.2.5"
#define SIFP_PKG_SIZE		1
#define SIFP_WAIT_IRQ_TIMEOUT_MS 3000

extern struct mtk_chip_config tran_mtk_chip_cfg;
extern void tran_netlink_send(struct tran_fp_data *tran_fp_datap, const int cmd);

static struct fp_dev_init_t silead_init_info = {
	.mode = 0,
	.bits = 8,
	.delay = 100,
	.speed = 8000000,
	.dev = "/dev/spidev0.0",
	.nl_id = TRAN_NETLINK_ROUTE,
	.dev_id = 0,
	.reserve = SIFP_PKG_SIZE << 12,
};

static u8 silead_dbg_level = 3;

/* ------------------------------------------------------------------ */
/*                           silead control node                      */
/* ------------------------------------------------------------------ */

static int silead_proc_show(struct seq_file *m, void *v)
{
	seq_printf(m, "%s\n", g_tran_fp_datap ? g_tran_fp_datap->vendor_name : "");
	return 0;
}

static int silead_proc_open(struct inode *inode, struct file *file)
{
	return single_open(file, silead_proc_show, NULL);
}

static const struct file_operations silead_proc_fops = {
	.owner = THIS_MODULE,
	.open = silead_proc_open,
	.read = seq_read,
	.release = single_release,
};

static int silead_proc_create_node(struct tran_fp_data *dev)
{
	if (!dev->pde)
		dev->pde = proc_create("fpsensor", 0666, NULL, &silead_proc_fops);
	return dev->pde ? 0 : -ENOMEM;
}

static void silead_report_key(struct tran_fp_data *dev, struct fp_dev_key_t *key)
{
	unsigned int code = KEY_UNKNOWN;
	int down = key->flag ? 1 : 0;

	switch (key->value) {
	case 1: code = KEY_UP; break;
	case 2: code = KEY_DOWN; break;
	case 3: code = KEY_RIGHT; break;
	case 4: code = KEY_LEFT; break;
	case 5: code = KEY_ENTER; break;
	case 6: code = KEY_ENTER; break;
	case 7: code = KEY_ENTER; break;
	default: break;
	}
	if (code == KEY_UNKNOWN || !dev->input)
		return;
	input_report_key(dev->input, code, down);
	input_sync(dev->input);
}

static long silead_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	struct tran_fp_data *dev = filp->private_data;
	long ret = 0;
	u8 val = 0;

	if (!dev)
		return -ENODEV;
	if (_IOC_TYPE(cmd) != SIFP_IOC_MAGIC)
		return -ENOTTY;

	switch (_IOC_NR(cmd)) {
	case 16: /* SIFP_IOC_INIT */ {
		if (arg && copy_to_user((void __user *)arg,
					&silead_init_info,
					sizeof(silead_init_info)))
			ret = -EFAULT;
		else
			TRAN_FP_INFO("silead init: dev=%s speed=%u nl=%u",
				     silead_init_info.dev,
				     silead_init_info.speed,
				     silead_init_info.nl_id);
		break;
	}
	case 17: /* SIFP_IOC_DEINIT */
		break;
	case 10: /* SIFP_IOC_RESET */ {
		u8 delay = 2;

		if (arg && copy_from_user(&delay, (void __user *)arg, 1)) {
			ret = -EFAULT;
			break;
		}
		if (dev->power_onoff && !dev->power_is_on) {
			dev->power_onoff(dev, true);
			mdelay(5);
		}
		if (dev->reset)
			dev->reset(dev, dev->inter_delay, dev->post_delay);
		break;
	}
	case 11: /* SIFP_IOC_ENABLE_IRQ */
		if (dev->enable_irq) {
			/*
			 * Only drop a stale completion when the IRQ was really
			 * disabled.  If it is already enabled, a touch may have
			 * arrived and completed it already; wiping it here made
			 * the HAL miss that touch and retry (slow/missed scans).
			 */
			if (!dev->irq_count)
				reinit_completion(&dev->silfp_completion);
			dev->enable_irq(dev);
			TRAN_FP_INFO("silead enable irq done");
		}
		break;
	case 12: /* SIFP_IOC_DISABLE_IRQ */
		if (dev->disable_irq)
			dev->disable_irq(dev);
		break;
	case 14: /* SIFP_IOC_CLR_IRQ */
		reinit_completion(&dev->silfp_completion);
		dev->RcvIRQ = 0;
		break;
	case 13: /* SIFP_IOC_WAIT_IRQ */ {
		long left;

		/*
		 * The silead INT line is held until the HAL reads the data
		 * over SPI, and the IRQ is edge triggered.  An edge that
		 * happened before we started waiting is not re-delivered, so
		 * check the pin level first instead of sleeping until timeout.
		 */
		if (gpio_is_valid(dev->irq_gpio) &&
		    gpio_get_value(dev->irq_gpio)) {
			val = 1;
			dev->RcvIRQ = 0;
			if (put_user(val, (u8 __user *)arg))
				ret = -EFAULT;
			break;
		}
		left = wait_for_completion_interruptible_timeout(
			&dev->silfp_completion,
			msecs_to_jiffies(SIFP_WAIT_IRQ_TIMEOUT_MS));
		if (left == -ERESTARTSYS) {
			ret = -EINTR;
			break;
		}
		val = (left > 0) ? 1 : 0;
		dev->RcvIRQ = 0;
		if (put_user(val, (u8 __user *)arg))
			ret = -EFAULT;
		break;
	}
	case 18: /* SIFP_IOC_IRQ_STATUS */
		val = 0;
		if (gpio_is_valid(dev->irq_gpio))
			val = gpio_get_value(dev->irq_gpio) ? 1 : 0;
		if (put_user(val, (u8 __user *)arg))
			ret = -EFAULT;
		break;
	case 15: /* SIFP_IOC_KEY_EVENT */ {
		struct fp_dev_key_t key;

		if (!arg || copy_from_user(&key, (void __user *)arg,
					   sizeof(key))) {
			ret = -EFAULT;
			break;
		}
		silead_report_key(dev, &key);
		break;
	}
	case 20: /* SIFP_IOC_SCR_STATUS */
		if (arg) {
			val = dev->fb_status ? 0 : 1;
			if (put_user(val, (u8 __user *)arg))
				ret = -EFAULT;
		} else {
			tran_netlink_send(dev, dev->fb_status ?
					  SIFP_IOC_SCR_OFF : SIFP_IOC_SCR_ON);
		}
		break;
	case 21: /* SIFP_IOC_GET_VER */ {
		char ver[10] = SIFP_VER_STR;

		if (arg && copy_to_user((void __user *)arg, ver, sizeof(ver)))
			ret = -EFAULT;
		break;
	}
	case 22: /* SIFP_IOC_SET_KMAP */ {
		struct fp_dev_kmap_t kmap;

		if (!arg || copy_from_user(&kmap, (void __user *)arg,
					   sizeof(kmap))) {
			ret = -EFAULT;
			break;
		}
		memcpy(dev->silead_kmap, kmap.k, sizeof(kmap.k));
		break;
	}
	case 23: /* SIFP_IOC_ACQ_SPI */
		if (dev->spi_clk_on)
			dev->spi_clk_on(dev);
		break;
	case 24: /* SIFP_IOC_RLS_SPI */
		if (dev->spi_clk_off)
			dev->spi_clk_off(dev);
		break;
	case 25: /* SIFP_IOC_PKG_SIZE */
		val = SIFP_PKG_SIZE;
		if (put_user(val, (u8 __user *)arg))
			ret = -EFAULT;
		break;
	case 26: /* SIFP_IOC_DBG_LEVEL */ {
		u8 level = 0;

		if (!arg)
			break;
		if (copy_from_user(&level, (void __user *)arg, 1) ||
		    level > 3) {
			ret = -EFAULT;
			break;
		}
		if (put_user(silead_dbg_level, (u8 __user *)arg))
			ret = -EFAULT;
		silead_dbg_level = level;
		break;
	}
	case 27: /* SIFP_IOC_WAKELOCK */
		if (arg) {
			if (copy_from_user(&val, (void __user *)arg, 1)) {
				ret = -EFAULT;
				break;
			}
			if (val && dev->tran_wakelock) {
#ifdef CONFIG_PM_SLEEP
				__pm_wakeup_event(dev->tran_wakelock,
						  msecs_to_jiffies(10000));
#else
				wake_lock_timeout(&dev->tran_wakelock,
						  msecs_to_jiffies(10000));
#endif
			}
		}
		break;
	case 28: /* SIFP_IOC_PWDN */
		val = SIFP_PWDN_NONE;
		if (arg && copy_from_user(&val, (void __user *)arg, 1)) {
			ret = -EFAULT;
			break;
		}
		if (!dev->power_onoff)
			break;
		if (val == SIFP_PWDN_POWEROFF) {
			dev->power_onoff(dev, false);
		} else if (val == SIFP_PWDN_FLASH) {
			dev->power_onoff(dev, false);
			msleep(200);
			dev->power_onoff(dev, true);
			mdelay(10);
		} else if (!dev->power_is_on) {
			dev->power_onoff(dev, true);
			mdelay(10);
		}
		break;
	case 29: /* SIFP_IOC_PROC_NODE */ {
		char vnd[SIFP_PROC_VND_LEN];
		size_t n = min_t(size_t, _IOC_SIZE(cmd), SIFP_PROC_VND_LEN - 1);

		if (!n)
			n = SIFP_PROC_VND_LEN - 1;
		if (arg) {
			memset(vnd, 0, sizeof(vnd));
			if (copy_from_user(vnd, (void __user *)arg, n)) {
				ret = -EFAULT;
				break;
			}
			strim(vnd);
			strlcpy(dev->vendor_name, vnd,
				sizeof(dev->vendor_name));
		}
		if (silead_proc_create_node(dev)) {
			TRAN_FP_ERROR("silfp_proc_create_node failed");
			ret = -ENOMEM;
		} else {
			TRAN_FP_INFO("silead proc node created, vendor=%s",
				     dev->vendor_name);
		}
		break;
	}
	case 30: /* SIFP_IOC_SET_FEATURE */
		if (arg && copy_from_user(&val, (void __user *)arg, 1)) {
			ret = -EFAULT;
			break;
		}
		dev->silead_feature = val;
		break;
	case 31: /* SIFP_IOC_GET_TP_TOUCH_INFO */ {
		struct fp_dev_touch_info info;
		size_t n = min_t(size_t, _IOC_SIZE(cmd), sizeof(info));

		memset(&info, 0, sizeof(info));
		if (arg && n && copy_to_user((void __user *)arg, &info, n))
			ret = -EFAULT;
		break;
	}
	case 19: /* SIFP_IOC_DEBUG */ {
		struct fp_dev_debug_t dbg;

		memset(&dbg, 0, sizeof(dbg));
		if (arg && copy_to_user((void __user *)arg, &dbg,
					min_t(size_t, _IOC_SIZE(cmd),
					      sizeof(dbg))))
			ret = -EFAULT;
		break;
	}
	default:
		TRAN_FP_INFO("silead unknown cmd 0x%08x nr=%u size=%u",
			     cmd, _IOC_NR(cmd), _IOC_SIZE(cmd));
		ret = -ENOTTY;
		break;
	}
	return ret;
}

static long silead_compat_ioctl(struct file *filp, unsigned int cmd,
				unsigned long arg)
{
	return silead_ioctl(filp, cmd, (unsigned long)compat_ptr(arg));
}

static int silead_fp_open(struct inode *inode, struct file *filp)
{
	struct tran_fp_data *dev = g_tran_fp_datap;

	if (!dev)
		return -ENODEV;
	filp->private_data = dev;
	nonseekable_open(inode, filp);
	TRAN_FP_INFO("silead_fp open");
	return 0;
}

static int silead_fp_release(struct inode *inode, struct file *filp)
{
	struct tran_fp_data *dev = filp->private_data;

	if (dev && dev->silead_async)
		fasync_helper(-1, filp, 0, &dev->silead_async);
	filp->private_data = NULL;
	return 0;
}

static int silead_fp_fasync(int fd, struct file *filp, int mode)
{
	struct tran_fp_data *dev = filp->private_data;

	if (!dev)
		return -ENODEV;
	return fasync_helper(fd, filp, mode, &dev->silead_async);
}

static unsigned int silead_fp_poll(struct file *filp, poll_table *wait)
{
	struct tran_fp_data *dev = filp->private_data;
	unsigned int ret = 0;

	if (!dev)
		return POLLERR;
	poll_wait(filp, &dev->silfp_wait, wait);
	if (dev->RcvIRQ)
		ret |= POLLIN | POLLRDNORM;
	return ret;
}

static const struct file_operations silead_fp_fops = {
	.owner = THIS_MODULE,
	.open = silead_fp_open,
	.release = silead_fp_release,
	.unlocked_ioctl = silead_ioctl,
	.compat_ioctl = silead_compat_ioctl,
	.poll = silead_fp_poll,
	.fasync = silead_fp_fasync,
};

/* ------------------------------------------------------------------ */
/*                       /dev/spidev0.0 emulation                     */
/* ------------------------------------------------------------------ */

static long tran_spidev_message(struct tran_fp_data *dev, unsigned int cmd,
				unsigned long arg, bool is_compat)
{
	struct spi_device *spi = dev->tran_fp_dev;
	struct spi_ioc_transfer *ux = NULL;
	struct spi_transfer *kx = NULL;
	struct spi_message msg;
	int n = _IOC_SIZE(cmd) / sizeof(struct spi_ioc_transfer);
	int i, ret = 0;

	if (!spi)
		return -ENODEV;
	if (n <= 0 || n > 16)
		return -EINVAL;

	ux = kcalloc(n, sizeof(*ux), GFP_KERNEL);
	kx = kcalloc(n, sizeof(*kx), GFP_KERNEL);
	if (!ux || !kx) {
		ret = -ENOMEM;
		goto out;
	}
	if (copy_from_user(ux, (void __user *)arg, n * sizeof(*ux))) {
		ret = -EFAULT;
		goto out;
	}

	spi_message_init(&msg);
	for (i = 0; i < n; i++) {
		void __user *txu = (void __user *)(unsigned long)ux[i].tx_buf;
		void __user *rxu = (void __user *)(unsigned long)ux[i].rx_buf;

		if (is_compat) {
			txu = compat_ptr((compat_uptr_t)ux[i].tx_buf);
			rxu = compat_ptr((compat_uptr_t)ux[i].rx_buf);
		}
		kx[i].len = ux[i].len;
		kx[i].speed_hz = ux[i].speed_hz;
		kx[i].delay_usecs = ux[i].delay_usecs;
		kx[i].bits_per_word = ux[i].bits_per_word;
		kx[i].cs_change = ux[i].cs_change;

		if (!ux[i].len)
			continue;
		if (ux[i].tx_buf) {
			u8 *tx = kmalloc(ux[i].len, GFP_KERNEL);

			if (!tx) {
				ret = -ENOMEM;
				goto out;
			}
			if (copy_from_user(tx, txu, ux[i].len)) {
				kfree(tx);
				ret = -EFAULT;
				goto out;
			}
			kx[i].tx_buf = tx;
		}
		if (ux[i].rx_buf) {
			u8 *rx = kzalloc(ux[i].len, GFP_KERNEL);

			if (!rx) {
				ret = -ENOMEM;
				goto out;
			}
			kx[i].rx_buf = rx;
		}
		spi_message_add_tail(&kx[i], &msg);
	}

	spi->controller_data = &tran_mtk_chip_cfg;
	if (dev->spi_clk_on)
		dev->spi_clk_on(dev);
	ret = spi_sync(spi, &msg);
	if (ret) {
		TRAN_FP_ERROR("spidev spi_sync failed: %d", ret);
		goto out;
	}
	ret = msg.actual_length;
	for (i = 0; i < n; i++) {
		void __user *rxu = (void __user *)(unsigned long)ux[i].rx_buf;

		if (!kx[i].rx_buf || !ux[i].rx_buf)
			continue;
		if (is_compat)
			rxu = compat_ptr((compat_uptr_t)ux[i].rx_buf);
		if (copy_to_user(rxu, kx[i].rx_buf, ux[i].len)) {
			ret = -EFAULT;
			goto out;
		}
	}
out:
	if (kx) {
		for (i = 0; i < n; i++) {
			kfree(kx[i].tx_buf);
			kfree(kx[i].rx_buf);
		}
	}
	kfree(kx);
	kfree(ux);
	return ret;
}

static long tran_spidev_ioctl(struct file *filp, unsigned int cmd,
			      unsigned long arg, bool is_compat)
{
	struct tran_fp_data *dev = filp->private_data;
	struct spi_device *spi;
	u8 u8v;
	u32 u32v;

	if (!dev || !dev->tran_fp_dev)
		return -ENODEV;
	spi = dev->tran_fp_dev;

	switch (cmd) {
	case SPI_IOC_RD_MODE:
	case SPI_IOC_RD_MODE32:
		u32v = spi->mode & (SPI_CPOL | SPI_CPHA | SPI_CS_HIGH |
				    SPI_LSB_FIRST | SPI_3WIRE | SPI_LOOP);
		if (cmd == SPI_IOC_RD_MODE)
			return put_user((u8)u32v, (u8 __user *)arg);
		return put_user(u32v, (u32 __user *)arg);
	case SPI_IOC_WR_MODE:
	case SPI_IOC_WR_MODE32:
		if (cmd == SPI_IOC_WR_MODE) {
			if (get_user(u8v, (u8 __user *)arg))
				return -EFAULT;
			u32v = u8v;
		} else {
			if (get_user(u32v, (u32 __user *)arg))
				return -EFAULT;
		}
		spi->mode = u32v & (SPI_CPOL | SPI_CPHA);
		spi_setup(spi);
		return 0;
	case SPI_IOC_RD_LSB_FIRST:
		u8v = (spi->mode & SPI_LSB_FIRST) ? 1 : 0;
		return put_user(u8v, (u8 __user *)arg);
	case SPI_IOC_WR_LSB_FIRST:
		if (get_user(u8v, (u8 __user *)arg))
			return -EFAULT;
		if (u8v)
			spi->mode |= SPI_LSB_FIRST;
		else
			spi->mode &= ~SPI_LSB_FIRST;
		spi_setup(spi);
		return 0;
	case SPI_IOC_RD_BITS_PER_WORD:
		u8v = spi->bits_per_word ? spi->bits_per_word : 8;
		return put_user(u8v, (u8 __user *)arg);
	case SPI_IOC_WR_BITS_PER_WORD:
		if (get_user(u8v, (u8 __user *)arg))
			return -EFAULT;
		if (u8v != 8)
			return -EINVAL;
		spi->bits_per_word = u8v;
		spi_setup(spi);
		return 0;
	case SPI_IOC_RD_MAX_SPEED_HZ:
		return put_user(spi->max_speed_hz, (u32 __user *)arg);
	case SPI_IOC_WR_MAX_SPEED_HZ:
		if (get_user(u32v, (u32 __user *)arg))
			return -EFAULT;
		if (u32v < 1000)
			return -EINVAL;
		spi->max_speed_hz = u32v;
		/* actually apply the new clock; without this the HAL's
		 * 8 MHz setting stayed at the DT default (4 MHz) and every
		 * scan read was slower than needed.
		 */
		spi_setup(spi);
		return 0;
	default:
		if (_IOC_TYPE(cmd) == SPI_IOC_MAGIC && _IOC_NR(cmd) == 0)
			return tran_spidev_message(dev, cmd, arg, is_compat);
		TRAN_FP_INFO("spidev unknown cmd 0x%08x", cmd);
		return -ENOTTY;
	}
}

static long tran_spidev_ioctl_native(struct file *filp, unsigned int cmd,
				     unsigned long arg)
{
	return tran_spidev_ioctl(filp, cmd, arg, false);
}

#ifdef CONFIG_COMPAT
static long tran_spidev_ioctl_compat(struct file *filp, unsigned int cmd,
				     unsigned long arg)
{
	return tran_spidev_ioctl(filp, cmd, (unsigned long)compat_ptr(arg), true);
}
#else
#define tran_spidev_ioctl_compat NULL
#endif

static int tran_spidev_open(struct inode *inode, struct file *filp)
{
	struct tran_fp_data *dev = g_tran_fp_datap;

	if (!dev)
		return -ENODEV;
	filp->private_data = dev;
	nonseekable_open(inode, filp);
	return 0;
}

static int tran_spidev_release(struct inode *inode, struct file *filp)
{
	filp->private_data = NULL;
	return 0;
}

static const struct file_operations tran_spidev_fops = {
	.owner = THIS_MODULE,
	.open = tran_spidev_open,
	.release = tran_spidev_release,
	.unlocked_ioctl = tran_spidev_ioctl_native,
	.compat_ioctl = tran_spidev_ioctl_compat,
};

/* ------------------------------------------------------------------ */
/*                        register / unregister                       */
/* ------------------------------------------------------------------ */

int tran_fp_silead_register(struct tran_fp_data *dev)
{
	int ret;

	dev->silead_miscdev.minor = MISC_DYNAMIC_MINOR;
	dev->silead_miscdev.name = "silead_fp";
	dev->silead_miscdev.fops = &silead_fp_fops;
	dev->silead_miscdev.mode = 0666;
	ret = misc_register(&dev->silead_miscdev);
	if (ret) {
		TRAN_FP_ERROR("silead_fp misc_register failed: %d", ret);
		return ret;
	}
	TRAN_FP_INFO("silead_fp device registered");

	dev->spidev_miscdev.minor = MISC_DYNAMIC_MINOR;
	dev->spidev_miscdev.name = "spidev0.0";
	dev->spidev_miscdev.fops = &tran_spidev_fops;
	dev->spidev_miscdev.mode = 0666;
	ret = misc_register(&dev->spidev_miscdev);
	if (ret) {
		TRAN_FP_ERROR("failed to register spidev device: %d", ret);
		misc_deregister(&dev->silead_miscdev);
		return ret;
	}
	TRAN_FP_INFO("spidev device has been registered");
	return 0;
}

void tran_fp_silead_unregister(struct tran_fp_data *dev)
{
	if (dev->spidev_miscdev.this_device)
		misc_deregister(&dev->spidev_miscdev);
	if (dev->silead_miscdev.this_device)
		misc_deregister(&dev->silead_miscdev);
}
