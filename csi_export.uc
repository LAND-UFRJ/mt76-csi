#!/usr/bin/ucode
use nl80211;

const MTK_NL80211_VENDOR_ID = 0x0ce7;
const MTK_NL80211_VENDOR_SUBCMD_CSI_CTRL = 0xc2;

const MTK_VENDOR_ATTR_CSI_CTRL_CFG_MODE = 1;
const MTK_VENDOR_ATTR_CSI_CTRL_CFG_TYPE = 2;
const MTK_VENDOR_ATTR_CSI_CTRL_CFG_VAL1 = 3;
const MTK_VENDOR_ATTR_CSI_CTRL_CFG_VAL2 = 4;
const MTK_VENDOR_ATTR_CSI_CTRL_MAC_ADDR = 5;
const MTK_VENDOR_ATTR_CSI_TIMER_ENABLE = 10;
const MTK_VENDOR_ATTR_CSI_TIMER_INTERVAL = 11;
const MTK_VENDOR_ATTR_CSI_STATIC_ADD = 13;
const MTK_VENDOR_ATTR_CSI_STATIC_DEL = 14;
const MTK_VENDOR_ATTR_CSI_FORCE_MODE = 15;

const CSI_DATA_ATTR_VER = 1;
const CSI_DATA_ATTR_TS = 3;
const CSI_DATA_ATTR_RSSI = 4;
const CSI_DATA_ATTR_SNR = 5;
const CSI_DATA_ATTR_BW = 6;
const CSI_DATA_ATTR_CH_IDX = 7;
const CSI_DATA_ATTR_TA = 8;
const CSI_DATA_ATTR_I = 9;
const CSI_DATA_ATTR_Q = 10;
const CSI_DATA_ATTR_INFO = 12;
const CSI_DATA_ATTR_TX_ANT = 14;
const CSI_DATA_ATTR_RX_ANT = 15;
const CSI_DATA_ATTR_MODE = 16;

const HTTP_SERVER = "http://192.168.1.100:8080/csi";
const COLLECTION_INTERVAL_MS = 10;

let nl = nl80211();
let http_client;

function mac_to_string(mac_array) {
	if (type(mac_array) != "array" || length(mac_array) < 6)
		return null;
	
	let parts = [];
	for (let i = 0; i < 6; i++) {
		parts.push(sprintf("%02x", mac_array[i]));
	}
	return join(",", parts);
}

function send_csi_to_server(data) {
	let res = http_client.post(HTTP_SERVER, {
		headers: {
			"Content-Type": "application/json"
		},
		body: json(data)
	});
	
	if (res && res.status == 200) {
		print("CSI enviado com sucesso\n");
	} else {
		print("Erro ao enviar CSI: " + (res?.status ?? "desconhecido") + "\n");
	}
}

function process_csi_data(csi_attrs) {
	let data = {
		timestamp: time(),
		mac: null,
		rssi: null,
		snr: null,
		bw: null,
		channel: null,
		mode: null,
		tx_ant: null,
		rx_ant: null,
		data_i: [],
		data_q: []
	};
	
	for (let attr in csi_attrs) {
		if (attr == CSI_DATA_ATTR_VER) {
			data.version = csi_attrs[attr];
		} else if (attr == CSI_DATA_ATTR_TS) {
			data.timestamp = csi_attrs[attr];
		} else if (attr == CSI_DATA_ATTR_RSSI) {
			data.rssi = csi_attrs[attr];
		} else if (attr == CSI_DATA_ATTR_SNR) {
			data.snr = csi_attrs[attr];
		} else if (attr == CSI_DATA_ATTR_BW) {
			data.bw = csi_attrs[attr];
		} else if (attr == CSI_DATA_ATTR_CH_IDX) {
			data.channel = csi_attrs[attr];
		} else if (attr == CSI_DATA_ATTR_MODE) {
			data.mode = csi_attrs[attr];
		} else if (attr == CSI_DATA_ATTR_TX_ANT) {
			data.tx_ant = csi_attrs[attr];
		} else if (attr == CSI_DATA_ATTR_RX_ANT) {
			data.rx_ant = csi_attrs[attr];
		} else if (attr == CSI_DATA_ATTR_TA) {
			data.mac = mac_to_string(csi_attrs[attr]);
		} else if (attr == CSI_DATA_ATTR_I) {
			data.data_i = csi_attrs[attr];
		} else if (attr == CSI_DATA_ATTR_Q) {
			data.data_q = csi_attrs[attr];
		}
	}
	
	if (data.mac != null) {
		send_csi_to_server(data);
	}
}

function enable_csi_collection(phy_name) {
	print("Iniciando coleta CSI em " + phy_name + "\n");
	
	nl.vendor({
		"vendor_id": MTK_NL80211_VENDOR_ID,
		"subcmd": MTK_NL80211_VENDOR_SUBCMD_CSI_CTRL,
		"data": {
			MTK_VENDOR_ATTR_CSI_CTRL_CFG_MODE: 1,
			MTK_VENDOR_ATTR_CSI_CTRL_CFG_TYPE: 5,
			MTK_VENDOR_ATTR_CSI_CTRL_CFG_VAL1: 1,
			MTK_VENDOR_ATTR_CSI_TIMER_ENABLE: 1,
			MTK_VENDOR_ATTR_CSI_TIMER_INTERVAL: COLLECTION_INTERVAL_MS
		}
	});
	
	print("Modo monitor ativado com timer de " + COLLECTION_INTERVAL_MS + "ms\n");
}

function add_static_device(phy_name, mac_addr) {
	let mac_array = [];
	let parts = split(mac_addr, ":");
	
	if (length(parts) != 6) {
		print("MAC inválido: " + mac_addr + "\n");
		return false;
	}
	
	for (let i = 0; i < 6; i++) {
		mac_array[i] = int("0x" + parts[i]);
	}
	
	nl.vendor({
		"vendor_id": MTK_NL80211_VENDOR_ID,
		"subcmd": MTK_NL80211_VENDOR_SUBCMD_CSI_CTRL,
		"data": {
			MTK_VENDOR_ATTR_CSI_STATIC_ADD: mac_array
		}
	});
	
	print("Dispositivo estático adicionado: " + mac_addr + "\n");
	return true;
}

function remove_static_device(phy_name, mac_addr) {
	let mac_array = [];
	let parts = split(mac_addr, ":");
	
	if (length(parts) != 6) {
		print("MAC inválido: " + mac_addr + "\n");
		return false;
	}
	
	for (let i = 0; i < 6; i++) {
		mac_array[i] = int("0x" + parts[i]);
	}
	
	nl.vendor({
		"vendor_id": MTK_NL80211_VENDOR_ID,
		"subcmd": MTK_NL80211_VENDOR_SUBCMD_CSI_CTRL,
		"data": {
			MTK_VENDOR_ATTR_CSI_STATIC_DEL: mac_array
		}
	});
	
	print("Dispositivo estático removido: " + mac_addr + "\n");
	return true;
}

function enable_force_mode(phy_name, interval_ms = 10) {
	nl.vendor({
		"vendor_id": MTK_NL80211_VENDOR_ID,
		"subcmd": MTK_NL80211_VENDOR_SUBCMD_CSI_CTRL,
		"data": {
			MTK_VENDOR_ATTR_CSI_FORCE_MODE: 1
		}
	});
	
	print("Forçar modo ativado (intervalo: " + interval_ms + "ms)\n");
}

function disable_csi(phy_name) {
	nl.vendor({
		"vendor_id": MTK_NL80211_VENDOR_ID,
		"subcmd": MTK_NL80211_VENDOR_SUBCMD_CSI_CTRL,
		"data": {
			MTK_VENDOR_ATTR_CSI_CTRL_CFG_MODE: 0
		}
	});
	
	print("Coleta CSI desativada\n");
}

function dump_csi(phy_name, count = 1) {
	let results = [];
	
	for (let i = 0; i < count; i++) {
		let res = nl.vendor({
			"vendor_id": MTK_NL80211_VENDOR_ID,
			"subcmd": MTK_NL80211_VENDOR_SUBCMD_CSI_CTRL,
			"data": {
				MTK_VENDOR_ATTR_CSI_CTRL_DUMP_NUM: 1
			}
		});
		
		if (res && res.data) {
			push(results, res.data);
		}
	}
	
	return results;
}

function monitor_csi(phy_name, callback) {
	nl.monitor("vendor", function(msg) {
		if (msg.vendor_id == MTK_NL80211_VENDOR_ID &&
		    msg.subcmd == MTK_NL80211_VENDOR_SUBCMD_CSI_CTRL) {
			if (callback) {
				callback(msg.data);
			}
		}
	});
}

function setup_csi_export(phy0_name, phy1_name, static_devices = []) {
	http_client = http.client();
	
	enable_csi_collection(phy0_name);
	enable_csi_collection(phy1_name);
	
	for (let device in static_devices) {
		add_static_device(phy0_name, device.mac);
		add_static_device(phy1_name, device.mac);
	}
	
	print("Configuração concluída. Monitorando: " + length(static_devices) + " dispositivos\n");
	
	return {
		"phy0": phy0_name,
		"phy1": phy1_name,
		"static_devices": static_devices
	};
}

export {
	enable_csi_collection,
	add_static_device,
	remove_static_device,
	enable_force_mode,
	disable_csi,
	dump_csi,
	monitor_csi,
	setup_csi_export,
	send_csi_to_server,
	process_csi_data
};
