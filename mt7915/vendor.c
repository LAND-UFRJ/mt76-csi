// SPDX-License-Identifier: ISC
/*
 * Copyright (C) 2020, MediaTek Inc. All rights reserved.
 */

#include <net/netlink.h>
#include <net/cfg80211.h>

#include "mt7915.h"
#include "mcu.h"
#include "vendor.h"

static const struct nla_policy
csi_ctrl_policy[NUM_MTK_VENDOR_ATTRS_CSI_CTRL] = {
	[MTK_VENDOR_ATTR_CSI_CTRL_CFG] = {.type = NLA_UNSPEC },
	[MTK_VENDOR_ATTR_CSI_CTRL_CFG_MODE] = { .type = NLA_UNSPEC },
	[MTK_VENDOR_ATTR_CSI_CTRL_CFG_TYPE] = { .type = NLA_UNSPEC },
	[MTK_VENDOR_ATTR_CSI_CTRL_CFG_VAL1] = { .type = NLA_UNSPEC },
	[MTK_VENDOR_ATTR_CSI_CTRL_CFG_VAL2] = { .type = NLA_UNSPEC },
	[MTK_VENDOR_ATTR_CSI_CTRL_MAC_ADDR] = { .type = NLA_UNSPEC },
	[MTK_VENDOR_ATTR_CSI_CTRL_INTERVAL] = { .type = NLA_UNSPEC },
	[MTK_VENDOR_ATTR_CSI_CTRL_DUMP_NUM] = { .type = NLA_UNSPEC },
	[MTK_VENDOR_ATTR_CSI_CTRL_DATA] = { .type = NLA_UNSPEC },
	[MTK_VENDOR_ATTR_CSI_TIMER_ENABLE] = { .type = NLA_U32 },
	[MTK_VENDOR_ATTR_CSI_TIMER_INTERVAL] = { .type = NLA_U32 },
	[MTK_VENDOR_ATTR_CSI_STATIC_LIST] = { .type = NLA_UNSPEC },
	[MTK_VENDOR_ATTR_CSI_STATIC_ADD] = { .type = NLA_UNSPEC },
	[MTK_VENDOR_ATTR_CSI_STATIC_DEL] = { .type = NLA_UNSPEC },
	[MTK_VENDOR_ATTR_CSI_FORCE_MODE] = { .type = NLA_U32 },
};

void mt7915_csi_timer_callback(struct timer_list *t)
{
	struct mt7915_phy *phy = from_timer(phy, t, csi.csi_timer);
	struct mt7915_static_dev *static_dev;
	u8 mac_addr[ETH_ALEN];

	if (!phy->csi.timer_enabled || !phy->csi.enable)
		return;

	spin_lock_bh(&phy->csi.static_lock);
	list_for_each_entry(static_dev, &phy->csi.static_list, list) {
		memcpy(mac_addr, static_dev->addr, ETH_ALEN);
		mt7915_mcu_set_csi(phy, 1, 5, 1, 0, mac_addr);
	}
	spin_unlock_bh(&phy->csi.static_lock);

	if (phy->csi.timer_running)
		mod_timer(&phy->csi.csi_timer,
			  jiffies + msecs_to_jiffies(phy->csi.timer_interval_ms));
}

void mt7915_force_timer_callback(struct timer_list *t)
{
	struct mt7915_phy *phy = from_timer(phy, t, csi.force_timer);

	if (!phy->csi.force_mode || !phy->csi.enable)
		return;

	mt7915_mcu_set_csi(phy, 1, 5, 1, 0, NULL);

	if (phy->csi.timer_running)
		mod_timer(&phy->csi.force_timer,
			  jiffies + msecs_to_jiffies(phy->csi.force_interval));
}

static struct mt7915_static_dev *
mt7915_csi_find_static_dev(struct mt7915_phy *phy, const u8 *addr)
{
	struct mt7915_static_dev *entry;

	list_for_each_entry(entry, &phy->csi.static_list, list) {
		if (ether_addr_equal(entry->addr, addr))
			return entry;
	}
	return NULL;
}

static int mt7915_csi_static_add(struct mt7915_phy *phy, const u8 *addr)
{
	struct mt7915_static_dev *dev;
	unsigned long flags;

	if (!addr || is_zero_ether_addr(addr))
		return -EINVAL;

	spin_lock_irqsave(&phy->csi.static_lock, flags);

	if (mt7915_csi_find_static_dev(phy, addr)) {
		spin_unlock_irqrestore(&phy->csi.static_lock, flags);
		return -EEXIST;
	}

	dev = kmalloc(sizeof(*dev), GFP_ATOMIC);
	if (!dev) {
		spin_unlock_irqrestore(&phy->csi.static_lock, flags);
		return -ENOMEM;
	}

	memcpy(dev->addr, addr, ETH_ALEN);
	dev->active = true;
	list_add_tail(&dev->list, &phy->csi.static_list);
	phy->csi.static_count++;

	spin_unlock_irqrestore(&phy->csi.static_lock, flags);

	dev_info(phy->dev->mt76.dev, "CSI: added static device %pM (count=%d)\n",
		 addr, phy->csi.static_count);
	return 0;
}

static int mt7915_csi_static_del(struct mt7915_phy *phy, const u8 *addr)
{
	struct mt7915_static_dev *entry, *tmp;
	unsigned long flags;
	bool found = false;

	if (!addr)
		return -EINVAL;

	spin_lock_irqsave(&phy->csi.static_lock, flags);
	list_for_each_entry_safe(entry, tmp, &phy->csi.static_list, list) {
		if (ether_addr_equal(entry->addr, addr) ||
		    (addr[0] == 0xff && addr[1] == 0xff)) {
			list_del(&entry->list);
			kfree(entry);
			phy->csi.static_count--;
			found = true;
			if (addr[0] != 0xff || addr[1] != 0xff)
				break;
		}
	}
	spin_unlock_irqrestore(&phy->csi.static_lock, flags);

	if (found)
		dev_info(phy->dev->mt76.dev, "CSI: removed static device %pM\n", addr);

	return found ? 0 : -ENOENT;
}

static void mt7915_csi_timer_start(struct mt7915_phy *phy)
{
	if (phy->csi.timer_running)
		return;

	phy->csi.timer_running = true;
	mod_timer(&phy->csi.csi_timer,
		  jiffies + msecs_to_jiffies(phy->csi.timer_interval_ms));
	dev_info(phy->dev->mt76.dev, "CSI: timer started (interval=%dms)\n",
		 phy->csi.timer_interval_ms);
}

static void mt7915_csi_timer_stop(struct mt7915_phy *phy)
{
	phy->csi.timer_running = false;
	del_timer_sync(&phy->csi.csi_timer);
	dev_info(phy->dev->mt76.dev, "CSI: timer stopped\n");
}

static void mt7915_force_timer_start(struct mt7915_phy *phy)
{
	if (phy->csi.force_interval == 0)
		phy->csi.force_interval = 10;

	mod_timer(&phy->csi.force_timer,
		  jiffies + msecs_to_jiffies(phy->csi.force_interval));
	dev_info(phy->dev->mt76.dev, "CSI: force mode started (interval=%dms)\n",
		 phy->csi.force_interval);
}

static void mt7915_force_timer_stop(struct mt7915_phy *phy)
{
	del_timer_sync(&phy->csi.force_timer);
	dev_info(phy->dev->mt76.dev, "CSI: force mode stopped\n");
}

struct csi_null_tone {
	u8 start;
	u8 end;
};

struct csi_reorder{
	u8 dest;
	u8 start;
	u8 end;
};

struct csi_mask {
	struct csi_null_tone null[10];
	u8 pilot[8];
	struct csi_reorder ro[3];
};

static const struct csi_mask csi_mask_groups[] = {
	/* OFDM */
	{ .null = { { 0 }, { 27, 37 } },
	  .ro = { {0, 0, 63} },
	},
	{ .null = { { 0, 69 }, { 96 }, { 123, 127 } },
	  .ro = { { 0, 96 }, { 38, 70, 95 }, { 1, 97, 122 } },
	},
	{ .null = { { 0, 5 }, { 32 }, { 59, 127 } },
	  .ro = { { 0, 32 }, { 38, 6, 31 }, { 1, 33, 58 } },
	},
	{ .null = { { 0, 5 }, { 32 }, { 59, 69 }, { 96 }, { 123, 127 } },
	  .ro = { { 0, 0, 127 } },
	},
	{ .null = { { 0, 133 }, { 160 }, { 187, 255 } },
	  .ro = { { 0, 160 }, { 1, 161, 186 }, { 38, 134, 159 } },
	},
	{ .null = { { 0, 197 }, { 224 }, { 251, 255 } },
	  .ro = { { 0, 224 }, { 1, 225, 250 }, { 38, 198, 223 } },
	},
	{ .null = { { 0, 5 }, { 32 }, { 59, 255 } },
	  .ro = { { 0, 32 }, { 1, 33, 58 }, { 38, 6, 31 } },
	},
	{ .null = { { 0, 69 }, { 96 }, { 123, 255 } },
	  .ro = { { 0, 96 }, { 1, 97, 122 }, { 38, 70, 95 } },
	},
	{ .null = { { 0, 133 }, { 160 }, { 187, 197 }, { 224 }, { 251, 255 } },
	  .ro = { { 0, 192 }, { 2, 198, 250 }, { 74, 134, 186 } },
	},
	{ .null = { { 0, 5 }, { 32 }, { 59, 69 }, { 96 }, { 123, 255 } },
	  .ro = { { 0, 64 }, { 2, 70, 122 }, { 74, 6, 58 } },
	},
	{ .null = { { 0, 5 }, { 32 }, { 59, 69 }, { 96 }, { 123, 133 },
		    { 160 }, { 187, 197 }, { 224 }, { 251, 255 } },
	  .ro = { { 0, 0, 255 } },
	},

	/* HT/VHT */
	{ .null = { { 0 }, { 29, 35 } },
	  .pilot = { 7, 21, 43, 57 },
	  .ro = { { 0, 0, 63 } },
	},
	{ .null = { { 0, 67 }, { 96 }, { 125, 127 } },
	  .pilot = { 75, 89, 103, 117 },
	  .ro = { { 0, 96 }, { 36, 68, 95 }, { 1, 97, 124 } },
	},
	{ .null = { { 0, 3 }, { 32 }, { 61, 127 } },
	  .pilot = { 11, 25, 39, 53 },
	  .ro = { { 0, 32 }, { 36, 4, 31 }, { 1, 33, 60 } },
	},
	{ .null = { { 0, 1 }, { 59, 69 }, { 127 } },
	  .pilot = { 11, 25, 53, 75, 103, 117 },
	  .ro = { { 0, 0, 127 } },
	},
	{ .null = { { 0, 131 }, { 160 }, { 189, 255 } },
	  .pilot = { 139, 153, 167, 181 },
	  .ro = { { 0, 160 }, { 1, 161, 188 }, { 36, 132, 159 } },
	},
	{ .null = { { 0, 195 }, { 224 }, { 253 }, { 255 } },
	  .pilot = { 203, 217, 231, 245 },
	  .ro = { { 0, 224 }, { 1, 225, 252 }, { 36, 196, 223 } },
	},
	{ .null = { { 0, 3 }, { 32 }, { 61, 255 } },
	  .pilot = { 11, 25, 39, 53 },
	  .ro = { { 0, 32 }, { 1, 33, 60 }, { 36, 4, 31 } },
	},
	{ .null = { { 0, 67 }, { 96 }, { 125, 255 } },
	  .pilot = { 75, 89, 103, 117 },
	  .ro = { { 0, 96 }, { 1, 97, 124 }, { 36, 68, 95 } },
	},
	{ .null = { { 0, 133 }, { 191, 193 }, { 251, 255 } },
	  .pilot = { 139, 167, 181, 203, 217, 245 },
	  .ro = { { 0, 192 }, { 2, 194, 250 }, { 70, 134, 190 } },
	},
	{ .null = { { 0, 5 }, { 63, 65 }, { 123, 127 } },
	  .pilot = { 11, 39, 53, 75, 89, 117 },
	  .ro = { { 0, 64 }, { 2, 66, 122 }, { 70, 6, 62 } },
	},
	{ .null = { { 0, 1 }, { 123, 133 }, { 255 } },
	  .pilot = { 11, 39, 75, 103, 153, 181, 217, 245 },
	  .ro = { { 0, 0, 255 } },
	},

	/* HE */
	{ .null = { { 0 }, { 31, 33 } },
	  .pilot = { 12, 29, 35, 52 },
	  .ro = { { 0, 0, 63 } },
	},
	{ .null = { { 30, 34 }, { 96 } },
	  .pilot = { 4, 21, 43, 60, 70, 87, 105, 122 },
	  .ro = { { 0, 96 }, { 34, 66, 95 }, { 1, 97, 126 } },
	},
	{ .null = { { 32 }, { 94, 98 } },
	  .pilot = { 6, 23, 41, 58, 68, 85, 107, 124 },
	  .ro = { { 0, 32 }, { 34, 2, 31 }, { 1, 31, 62 } },
	},
	{ .null = { { 0 }, { 62, 66 } },
	  .pilot = { 9, 26, 36, 53, 75, 92, 102, 119 },
	  .ro = { { 0, 0, 127 } },
	},
	{ .null = { { 30, 34 }, { 160 } },
	  .pilot = { 4, 21, 43, 60, 137, 154, 166, 183 },
	  .ro = { { 0, 160 }, { 1, 161, 190 }, { 34, 130, 159 } },
	},
	{ .null = { { 94, 98 }, { 224 } },
	  .pilot = { 68, 85, 107, 124, 201, 218, 230, 247 },
	  .ro = { { 0, 224 }, { 1, 225, 254 }, { 34, 194, 223 } },
	},
	{ .null = { { 32 }, { 158, 162 } },
	  .pilot = { 9, 26, 38, 55, 132, 149, 171, 188 },
	  .ro = { { 0, 32 }, { 1, 33, 62 }, { 34, 2, 31 } },
	},
	{ .null = { { 96 }, { 222, 226 } },
	  .pilot = { 73, 90, 102, 119, 196, 213, 235, 252 },
	  .ro = { { 0, 96 }, { 1, 97, 126 }, { 34, 66, 95 } },
	},
	{ .null = { { 62, 66 }, { 192 } },
	  .pilot = { 36, 53, 75, 92, 169, 186, 198, 215 },
	  .ro = { { 0, 192 }, { 1, 193, 253 }, { 67, 131, 191 } },
	},
	{ .null = { { 64 }, { 190, 194 } },
	  .pilot = { 41, 58, 70, 87, 164, 181, 203, 220 },
	  .ro = { { 0, 64 }, { 1, 65, 125 }, { 67, 3, 63 } },
	},
	{ .null = { { 0 }, { 126, 130 } },
	  .pilot = { 6, 23, 100, 117, 139, 156, 233, 250 },
	  .ro = { { 0, 0, 255 } },
	},
};

static inline u8 csi_group_idx(u8 mode, u8 ch_bw, u8 data_bw, u8 pri_ch_idx)
{
	if (ch_bw < 2 || data_bw < 1)
		return mode * 11 + ch_bw * ch_bw + pri_ch_idx;
	else
		return mode * 11 + ch_bw * ch_bw + (data_bw + 1) * 2 + pri_ch_idx;
}

static u32 mt7915_vendor_get_u32_default(struct nlattr **tb, int attr, u32 default_val)
{
	if (!tb[attr])
		return default_val;

	if (nla_len(tb[attr]) == sizeof(u8))
		return nla_get_u8(tb[attr]);
	if (nla_len(tb[attr]) == sizeof(u16))
		return nla_get_u16(tb[attr]);
	if (nla_len(tb[attr]) == sizeof(u32))
		return nla_get_u32(tb[attr]);

	return default_val;
}

static int mt7915_vendor_csi_ctrl(struct wiphy *wiphy,
				  struct wireless_dev *wdev,
				  const void *data,
				  int data_len)
{
	pr_emerg("CSI: !!! CHEGOU NA MINHA FUNCAO DOIT !!!\n");
	struct ieee80211_hw *hw = wiphy_to_ieee80211_hw(wiphy);
	struct mt7915_phy *phy = mt7915_hw_phy(hw);
	struct nlattr *tb[NUM_MTK_VENDOR_ATTRS_CSI_CTRL];
	u8 mode = 0, type = 0, v1 = 0, v2 = 0;
	u8 mac_addr[ETH_ALEN] = {};
	bool has_cfg = false;
	int err;

	dev_info(wiphy_dev(wiphy), "CSI: vendor_csi_ctrl chamado! len=%d\n", data_len);

	err = nla_parse(tb, MTK_VENDOR_ATTR_CSI_CTRL_MAX, data, data_len,
			NULL, NULL);
	if (err) {
		dev_err(wiphy_dev(wiphy), "CSI: erro no nla_parse = %d\n", err);
		return err;
	}

	/* Try to get from top level first */
	if (tb[MTK_VENDOR_ATTR_CSI_CTRL_CFG_MODE]) {
		mode = mt7915_vendor_get_u32_default(tb, MTK_VENDOR_ATTR_CSI_CTRL_CFG_MODE, 0);
		has_cfg = true;
	}
	if (tb[MTK_VENDOR_ATTR_CSI_CTRL_CFG_TYPE]) {
		type = mt7915_vendor_get_u32_default(tb, MTK_VENDOR_ATTR_CSI_CTRL_CFG_TYPE, 0);
		has_cfg = true;
	}
	if (tb[MTK_VENDOR_ATTR_CSI_CTRL_CFG_VAL1]) {
		v1 = mt7915_vendor_get_u32_default(tb, MTK_VENDOR_ATTR_CSI_CTRL_CFG_VAL1, 0);
		has_cfg = true;
	}
	if (tb[MTK_VENDOR_ATTR_CSI_CTRL_CFG_VAL2]) {
		v2 = mt7915_vendor_get_u32_default(tb, MTK_VENDOR_ATTR_CSI_CTRL_CFG_VAL2, 0);
		has_cfg = true;
	}

	/* Overwrite with nested if present */
	if (tb[MTK_VENDOR_ATTR_CSI_CTRL_CFG]) {
		struct nlattr *cur;
		int rem;

		dev_info(wiphy_dev(wiphy), "CSI: found nested CFG attribute\n");
		nla_for_each_nested(cur, tb[MTK_VENDOR_ATTR_CSI_CTRL_CFG], rem) {
			u32 val = 0;
			if (nla_len(cur) == 1) val = nla_get_u8(cur);
			else if (nla_len(cur) == 2) val = nla_get_u16(cur);
			else if (nla_len(cur) == 4) val = nla_get_u32(cur);

			switch(nla_type(cur)) {
			case MTK_VENDOR_ATTR_CSI_CTRL_CFG_MODE:
				mode = val;
				has_cfg = true;
				break;
			case MTK_VENDOR_ATTR_CSI_CTRL_CFG_TYPE:
				type = val;
				has_cfg = true;
				break;
			case MTK_VENDOR_ATTR_CSI_CTRL_CFG_VAL1:
				v1 = val;
				has_cfg = true;
				break;
			case MTK_VENDOR_ATTR_CSI_CTRL_CFG_VAL2:
				v2 = val;
				has_cfg = true;
				break;
			};
		}
	}

	if (has_cfg) {
		dev_info(wiphy_dev(wiphy), "CSI: config parsed - mode=%d type=%d v1=%d v2=%d\n",
			 mode, type, v1, v2);

		if (tb[MTK_VENDOR_ATTR_CSI_CTRL_MAC_ADDR]) {
			if (nla_len(tb[MTK_VENDOR_ATTR_CSI_CTRL_MAC_ADDR]) == ETH_ALEN) {
				memcpy(mac_addr, nla_data(tb[MTK_VENDOR_ATTR_CSI_CTRL_MAC_ADDR]), ETH_ALEN);
				dev_info(wiphy_dev(wiphy), "CSI: MAC addr parsed from binary\n");
			} else {
				struct nlattr *cur;
				int rem, idx = 0;
				nla_for_each_nested(cur, tb[MTK_VENDOR_ATTR_CSI_CTRL_MAC_ADDR], rem) {
					if (idx < ETH_ALEN)
						mac_addr[idx++] = nla_get_u8(cur);
				}
				dev_info(wiphy_dev(wiphy), "CSI: MAC addr parsed from nested\n");
			}
		}

		mt7915_mcu_set_csi(phy, mode, type, v1, v2, mac_addr);

		spin_lock_bh(&phy->csi.csi_lock);

		phy->csi.enable = !!mode;

		if (mode == 2 && type == 5) {
			if (v1 >= 1)
				phy->csi.mask = 1;
			if (v1 == 2)
				phy->csi.reorder = 1;
		}

		/* clean up old csi stats */
		if ((mode == 0 || mode == 2) && !list_empty(&phy->csi.csi_list)) {
			struct csi_data *c, *tmp_c;

			list_for_each_entry_safe(c, tmp_c, &phy->csi.csi_list,
						 node) {
				list_del(&c->node);
				kfree(c);
				phy->csi.count--;
			}
		} else if (mode == 1) {
			phy->csi.last_record = 0;
		}

		spin_unlock_bh(&phy->csi.csi_lock);
	}

	if (tb[MTK_VENDOR_ATTR_CSI_CTRL_INTERVAL])
		phy->csi.interval = nla_get_u32(tb[MTK_VENDOR_ATTR_CSI_CTRL_INTERVAL]);

	if (tb[MTK_VENDOR_ATTR_CSI_TIMER_ENABLE]) {
		u32 enable = nla_get_u32(tb[MTK_VENDOR_ATTR_CSI_TIMER_ENABLE]);
		
		phy->csi.timer_enabled = !!enable;
		phy->csi.timer_interval_ms = phy->csi.timer_interval_ms ?: 10;
		
		if (enable) {
			mt7915_csi_timer_start(phy);
		} else {
			mt7915_csi_timer_stop(phy);
		}
	}

	if (tb[MTK_VENDOR_ATTR_CSI_TIMER_INTERVAL]) {
		u32 interval = nla_get_u32(tb[MTK_VENDOR_ATTR_CSI_TIMER_INTERVAL]);
		if (interval > 0) {
			phy->csi.timer_interval_ms = interval;
			if (phy->csi.timer_running)
				mt7915_csi_timer_start(phy);
		}
	}

	if (tb[MTK_VENDOR_ATTR_CSI_STATIC_ADD]) {
		struct nlattr *attr = tb[MTK_VENDOR_ATTR_CSI_STATIC_ADD];
		u8 addr[ETH_ALEN];
		
		if (nla_len(attr) == ETH_ALEN) {
			memcpy(addr, nla_data(attr), ETH_ALEN);
			mt7915_csi_static_add(phy, addr);
		}
	}

	if (tb[MTK_VENDOR_ATTR_CSI_STATIC_DEL]) {
		struct nlattr *attr = tb[MTK_VENDOR_ATTR_CSI_STATIC_DEL];
		u8 addr[ETH_ALEN];
		
		if (nla_len(attr) == ETH_ALEN) {
			memcpy(addr, nla_data(attr), ETH_ALEN);
			mt7915_csi_static_del(phy, addr);
		} else if (nla_len(attr) == 1 && nla_get_u8(attr) == 0xff) {
			u8 broadcast[ETH_ALEN] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
			mt7915_csi_static_del(phy, broadcast);
		}
	}

	if (tb[MTK_VENDOR_ATTR_CSI_FORCE_MODE]) {
		u32 force = nla_get_u32(tb[MTK_VENDOR_ATTR_CSI_FORCE_MODE]);
		
		phy->csi.force_mode = !!force;
		if (force) {
			phy->csi.force_interval = phy->csi.force_interval ?: 10;
			mt7915_force_timer_start(phy);
		} else {
			mt7915_force_timer_stop(phy);
		}
	}

	return 0;
}

static void
mt7915_vendor_csi_tone_mask(struct mt7915_phy *phy, struct csi_data *csi)
{
	static const u8 mode_map[] = {
		[MT_PHY_TYPE_OFDM] = 0,
		[MT_PHY_TYPE_HT] = 1,
		[MT_PHY_TYPE_VHT] = 1,
		[MT_PHY_TYPE_HE_SU] = 2,
	};
	const struct csi_mask *cmask;
	int i;

	if (csi->rx_mode == MT_PHY_TYPE_CCK || !phy->csi.mask)
		return;

	if (csi->data_bw == IEEE80211_STA_RX_BW_40)
		csi->pri_ch_idx /= 2;

	cmask = &csi_mask_groups[csi_group_idx(mode_map[csi->rx_mode],
					       csi->ch_bw,
					       csi->data_bw,
					       csi->pri_ch_idx)];

	for (i = 0; i < 10; i++) {
		const struct csi_null_tone *ntone = &cmask->null[i];
		u8 start = ntone->start;
		u8 end = ntone->end;
		int j;

		if (!start && !end && i > 0)
			break;

		if (!end)
			end = start;

		for (j = start; j <= end; j++) {
			csi->data_i[j] = 0;
			csi->data_q[j] = 0;
		}
	}

	for (i = 0; i < 8; i++) {
		u8 pilot = cmask->pilot[i];

		if (!pilot)
			break;

		csi->data_i[pilot] = 0;
		csi->data_q[pilot] = 0;
	}

	if (!phy->csi.reorder)
		return;

	for (i = 0; i < 3; i++) {
		const struct csi_reorder *ro = &cmask->ro[i];
		u8 dest = ro->dest;
		u8 start = ro->start;
		u8 end = ro->end;

		if (!dest && !start && !end)
			break;

		if (dest == start)
			continue;

		if (end) {
			memmove(&csi->data_i[dest], &csi->data_i[start],
				(end - start + 1) * 2);
			memmove(&csi->data_q[dest], &csi->data_q[start],
				(end - start + 1) * 2);
		} else {
			csi->data_i[dest] = csi->data_i[start];
			csi->data_q[dest] = csi->data_q[start];
		}
	}
}

static int
mt7915_vendor_csi_ctrl_dump(struct wiphy *wiphy, struct wireless_dev *wdev,
			    struct sk_buff *skb, const void *data, int data_len,
			    unsigned long *storage)
{
#define RESERVED_SET	BIT(31)
	struct ieee80211_hw *hw = wiphy_to_ieee80211_hw(wiphy);
	struct mt7915_phy *phy = mt7915_hw_phy(hw);
	struct nlattr *tb[NUM_MTK_VENDOR_ATTRS_CSI_CTRL];
	int err = 0;

	if (*storage & RESERVED_SET) {
		if ((*storage & GENMASK(15, 0)) == 0)
			return -ENOENT;
		(*storage)--;
	}

	if (data) {
		err = nla_parse(tb, MTK_VENDOR_ATTR_CSI_CTRL_MAX, data, data_len,
				csi_ctrl_policy, NULL);
		if (err) {
			dev_err(wiphy_dev(wiphy), "CSI dump: erro no nla_parse = %d\n", err);
			return err;
		}
	}

	if (!(*storage & RESERVED_SET) && tb[MTK_VENDOR_ATTR_CSI_CTRL_DUMP_NUM]) {
		*storage = mt7915_vendor_get_u32_default(tb, MTK_VENDOR_ATTR_CSI_CTRL_DUMP_NUM, 0);
		*storage |= RESERVED_SET;
	}

	spin_lock_bh(&phy->csi.csi_lock);

	if (!list_empty(&phy->csi.csi_list)) {
		struct csi_data *csi;
		void *a, *b;
		int i;

		csi = list_first_entry(&phy->csi.csi_list, struct csi_data, node);

		mt7915_vendor_csi_tone_mask(phy, csi);

		a = nla_nest_start(skb, MTK_VENDOR_ATTR_CSI_CTRL_DATA);

		if (nla_put_u8(skb, MTK_VENDOR_ATTR_CSI_DATA_VER, 1) ||
		    nla_put_u8(skb, MTK_VENDOR_ATTR_CSI_DATA_RSSI, csi->rssi) ||
		    nla_put_u8(skb, MTK_VENDOR_ATTR_CSI_DATA_SNR, csi->snr) ||
		    nla_put_u8(skb, MTK_VENDOR_ATTR_CSI_DATA_BW, csi->data_bw) ||
		    nla_put_u8(skb, MTK_VENDOR_ATTR_CSI_DATA_CH_IDX, csi->pri_ch_idx) ||
		    nla_put_u8(skb, MTK_VENDOR_ATTR_CSI_DATA_MODE, csi->rx_mode))
			goto out;

		if (nla_put_u16(skb, MTK_VENDOR_ATTR_CSI_DATA_TX_ANT, csi->tx_idx) ||
		    nla_put_u16(skb, MTK_VENDOR_ATTR_CSI_DATA_RX_ANT, csi->rx_idx))
			goto out;

		if (nla_put_u32(skb, MTK_VENDOR_ATTR_CSI_DATA_INFO, csi->info) ||
		    nla_put_u32(skb, MTK_VENDOR_ATTR_CSI_DATA_H_IDX, csi->h_idx) ||
		    nla_put_u32(skb, MTK_VENDOR_ATTR_CSI_DATA_TS, csi->ts))
			goto out;

		b = nla_nest_start(skb, MTK_VENDOR_ATTR_CSI_DATA_TA);
			for (i = 0; i < ARRAY_SIZE(csi->ta); i++)
				if (nla_put_u8(skb, i, csi->ta[i]))
					goto out;
		nla_nest_end(skb, b);

		b = nla_nest_start(skb, MTK_VENDOR_ATTR_CSI_DATA_I);
			for (i = 0; i < ARRAY_SIZE(csi->data_i); i++)
				if (nla_put_u16(skb, i, csi->data_i[i]))
					goto out;
		nla_nest_end(skb, b);

		b = nla_nest_start(skb, MTK_VENDOR_ATTR_CSI_DATA_Q);
			for (i = 0; i < ARRAY_SIZE(csi->data_q); i++)
				if (nla_put_u16(skb, i, csi->data_q[i]))
					goto out;
		nla_nest_end(skb, b);

		nla_nest_end(skb, a);

		list_del(&csi->node);
		kfree(csi);
		phy->csi.count--;

		err = phy->csi.count;
	}
out:
	spin_unlock_bh(&phy->csi.csi_lock);

	return err;
}

static const struct wiphy_vendor_command mt7915_vendor_commands[] = {
	{
		.info = {
			.vendor_id = MTK_NL80211_VENDOR_ID,
			.subcmd = MTK_NL80211_VENDOR_SUBCMD_CSI_CTRL,
		},
		.flags = WIPHY_VENDOR_CMD_NEED_WDEV |
			 WIPHY_VENDOR_CMD_NEED_NETDEV |
			 WIPHY_VENDOR_CMD_NEED_RUNNING,
		.doit = mt7915_vendor_csi_ctrl,
		.dumpit = mt7915_vendor_csi_ctrl_dump,
                .policy = VENDOR_CMD_RAW_DATA,
                .maxattr = 0,
	}
};

void mt7915_vendor_register(struct mt7915_phy *phy)
{
	phy->mt76->hw->wiphy->vendor_commands = mt7915_vendor_commands;
	phy->mt76->hw->wiphy->n_vendor_commands = ARRAY_SIZE(mt7915_vendor_commands);
}
