// SPDX-License-Identifier: GPL-2.0
/*
 * Silead fingerprint HAL compatibility layer for the Transsion tran_fp driver.
 *
 * The KG8 vendor stack runs vendor.silead.hardware.fingerprintext@1.0-service
 * which expects:
 *   - /dev/silead_fp   : control channel (power / reset / irq / netlink)
 *   - /dev/spidev0.0   : raw SPI channel used by the HAL itself
 * Both nodes are provided by the tran_fp driver because the SPI controller
 * is owned by the tran_fp spi_device.
 */

#ifndef __TRAN_FP_SILEAD_H__
#define __TRAN_FP_SILEAD_H__

#include <linux/types.h>
#include <linux/ioctl.h>

#define SIFP_IOC_MAGIC	's'

#define SIFP_IOC_RESET		_IOW(SIFP_IOC_MAGIC, 10, u8)
#define SIFP_IOC_ENABLE_IRQ	_IO(SIFP_IOC_MAGIC, 11)
#define SIFP_IOC_DISABLE_IRQ	_IO(SIFP_IOC_MAGIC, 12)
#define SIFP_IOC_WAIT_IRQ	_IOR(SIFP_IOC_MAGIC, 13, u8)
#define SIFP_IOC_CLR_IRQ	_IO(SIFP_IOC_MAGIC, 14)
#define SIFP_IOC_KEY_EVENT	_IOW(SIFP_IOC_MAGIC, 15, struct fp_dev_key_t)
#define SIFP_IOC_INIT		_IOR(SIFP_IOC_MAGIC, 16, struct fp_dev_init_t)
#define SIFP_IOC_DEINIT		_IO(SIFP_IOC_MAGIC, 17)
#define SIFP_IOC_IRQ_STATUS	_IOR(SIFP_IOC_MAGIC, 18, u8)
#define SIFP_IOC_DEBUG		_IOR(SIFP_IOC_MAGIC, 19, struct fp_dev_debug_t)
#define SIFP_IOC_SCR_STATUS	_IOR(SIFP_IOC_MAGIC, 20, u8)
#define SIFP_IOC_GET_VER	_IOR(SIFP_IOC_MAGIC, 21, char[10])
#define SIFP_IOC_SET_KMAP	_IOW(SIFP_IOC_MAGIC, 22, u16[7])
#define SIFP_IOC_ACQ_SPI	_IO(SIFP_IOC_MAGIC, 23)
#define SIFP_IOC_RLS_SPI	_IO(SIFP_IOC_MAGIC, 24)
#define SIFP_IOC_PKG_SIZE	_IOR(SIFP_IOC_MAGIC, 25, u8)
#define SIFP_IOC_DBG_LEVEL	_IOWR(SIFP_IOC_MAGIC, 26, u8)
#define SIFP_IOC_WAKELOCK	_IOW(SIFP_IOC_MAGIC, 27, u8)
#define SIFP_IOC_PWDN		_IOW(SIFP_IOC_MAGIC, 28, u8)
#define SIFP_IOC_PROC_NODE	_IOW(SIFP_IOC_MAGIC, 29, char[32])
#define SIFP_IOC_SET_FEATURE	_IOW(SIFP_IOC_MAGIC, 30, u8)
#define SIFP_IOC_GET_TP_TOUCH_INFO _IOR(SIFP_IOC_MAGIC, 31, struct fp_dev_touch_info)

#define SIFP_IOC_SCR_OFF	2
#define SIFP_IOC_SCR_ON		3

#define SIFP_PWDN_NONE		0
#define SIFP_PWDN_POWEROFF	1
#define SIFP_PWDN_FLASH		2

#define SIFP_FEATURE_FLASH_CS	0x01

#define SIFP_DEVNAME_LEN	16
#define SIFP_PROC_VND_LEN	32

struct fp_dev_init_t {
	u8 mode;
	u8 bits;
	u16 delay;
	u32 speed;
	char dev[SIFP_DEVNAME_LEN];
	u8 nl_id;
	u8 dev_id;
	u16 reserve;
	u32 reg;
	char ta[SIFP_DEVNAME_LEN];
};

struct fp_dev_key_t {
	int value;
	u32 flag;
};

struct fp_dev_debug_t {
	u8 cmd[4];
};

struct fp_dev_kmap_t {
	u16 k[7];
};

struct fp_dev_touch_info {
	u8 touch_state;
	u8 area_rate;
	u16 x;
	u16 y;
};

int tran_fp_silead_register(struct tran_fp_data *dev);
void tran_fp_silead_unregister(struct tran_fp_data *dev);

#endif /* __TRAN_FP_SILEAD_H__ */
