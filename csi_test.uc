#!/usr/bin/ucode
use nl80211;

const MTK_NL80211_VENDOR_ID = 0x0ce7;
const MTK_NL80211_VENDOR_SUBCMD_CSI_CTRL = 0xc2;
const MTK_NL80211_VENDOR_SUBCMD_CSI_FORCE = 0xc3;

const MTK_VENDOR_ATTR_CSI_CTRL_CFG_MODE = 1;
const MTK_VENDOR_ATTR_CSI_CTRL_CFG_TYPE = 2;
const MTK_VENDOR_ATTR_CSI_CTRL_CFG_VAL1 = 3;
const MTK_VENDOR_ATTR_CSI_CTRL_CFG_VAL2 = 4;
const MTK_VENDOR_ATTR_CSI_CTRL_MAC_ADDR = 5;

let nl = nl80211();

function save_binary_file(filename, data) {
	let f = file(filename, "w");
	for (let i = 0; i < length(data); i++) {
		f.write(data[i]);
	}
	f.close();
}

function exec_cmd(cmd) {
	print("Executando: " + cmd + "\n");
	let result = exec(cmd);
	print(result + "\n");
	return result;
}

function csi_basic_on() {
	print("=== TESTE 1003: Ativar captura CSI basica (cfg=0) ===\n");
	
	let cmd_hex = "08 00 02 00 01 00 00 00 08 00 03 00 00 00 00 00 08 00 04 00 ff 00 00 00 08 00 05 00 00 00 00 00 0a 00 06 00 ff ff ff ff ff ff 00 00";
	let data = [];
	let parts = split(cmd_hex, " ");
	for (let i = 0; i < length(parts); i++) {
		push(data, int("0x" + parts[i]));
	}
	
	save_binary_file("/tmp/csi_basic.bin", data);
	exec_cmd("iw dev phy1-ap0 vendor send 0x0ce7 c2 /tmp/csi_basic.bin");
	
	print("Aguardando 2s para verificar logs...\n");
	exec("sleep 2");
	exec_cmd("dmesg | tail -30");
}

function csi_basic_stop() {
	print("=== TESTE 1003: Parar captura CSI ===\n");
	
	let cmd_hex = "08 00 02 00 00 00 00 00 08 00 03 00 00 00 00 00 08 00 04 00 ff 00 00 00 08 00 05 00 00 00 00 00 0a 00 06 00 ff ff ff ff ff ff 00 00";
	let data = [];
	let parts = split(cmd_hex, " ");
	for (let i = 0; i < length(parts); i++) {
		push(data, int("0x" + parts[i]));
	}
	
	save_binary_file("/tmp/csi_stop.bin", data);
	exec_cmd("iw dev phy1-ap0 vendor send 0x0ce7 c2 /tmp/csi_stop.bin");
	print("Captura parada.\n");
}

function force_csi_on() {
	print("=== TESTE 1006: Ativar Forced Capture (0xc3) ===\n");
	
	let data = [0x01, 0x00, 0x00, 0x00];
	save_binary_file("/tmp/csi_force_on.bin", data);
	exec_cmd("iw dev phy1-ap0 vendor send 0x0ce7 c3 /tmp/csi_force_on.bin");
	
	print("Forced capture ATIVADO.\n");
	exec("sleep 1");
	exec_cmd("dmesg | tail -30");
}

function force_csi_off() {
	print("=== TESTE 1006: Desativar Forced Capture ===\n");
	
	let data = [0x00, 0x00, 0x00, 0x00];
	save_binary_file("/tmp/csi_force_off.bin", data);
	exec_cmd("iw dev phy1-ap0 vendor send 0x0ce7 c3 /tmp/csi_force_off.bin");
	print("Forced capture DESATIVADO.\n");
}

function combined_on() {
	print("=== TESTE 1007: Ativar Combined (0xc3) ===\n");
	
	let data = [0x01, 0x00, 0x00, 0x00];
	save_binary_file("/tmp/csi_combined_on.bin", data);
	exec_cmd("iw dev phy1-ap0 vendor send 0x0ce7 c3 /tmp/csi_combined_on.bin");
	
	print("Modo combinado ATIVADO.\n");
	exec("sleep 1");
	exec_cmd("dmesg | tail -30");
}

function combined_off() {
	print("=== TESTE 1007: Desativar Combined ===\n");
	
	let data = [0x00, 0x00, 0x00, 0x00];
	save_binary_file("/tmp/csi_combined_off.bin", data);
	exec_cmd("iw dev phy1-ap0 vendor send 0x0ce7 c3 /tmp/csi_combined_off.bin");
	print("Modo combinado DESATIVADO.\n");
}

function test_with_mac(mac_str) {
	print("=== TESTE: Capture com MAC especifico ===\n");
	print("MAC: " + mac_str + "\n");
	
	let mac_arr = [];
	let parts = split(mac_str, ":");
	for (let i = 0; i < 6; i++) {
		push(mac_arr, int("0x" + parts[i]));
	}
	
	let cmd_hex = "08 00 02 00 01 00 00 00 08 00 03 00 00 00 00 00 08 00 04 00 ff 00 00 00 08 00 05 00 00 00 00 00 0a 00 06 00";
	
	let data = [];
	let hex_parts = split(cmd_hex, " ");
	for (let i = 0; i < length(hex_parts); i++) {
		push(data, int("0x" + hex_parts[i]));
	}
	
	for (let i = 0; i < 6; i++) {
		push(data, mac_arr[i]);
	}
	push(data, 0x00);
	push(data, 0x00);
	
	save_binary_file("/tmp/csi_mac.bin", data);
	exec_cmd("iw dev phy1-ap0 vendor send 0x0ce7 c2 /tmp/csi_mac.bin");
}

function check_logs() {
	print("=== Verificando logs do driver ===\n");
	exec_cmd("dmesg | grep -i csi | tail -50");
}

function help() {
	print("");
	print("========================================");
	print("  CSI TEST UC - Menu de Testes");
	print("========================================");
	print("");
	print("PATCH 1003 (Base CSI Support):");
	print("  csi_basic_on()    - Ativar captura basica (cfg=0)");
	print("  csi_basic_stop()  - Parar captura");
	print("");
	print("PATCH 1006 (Forced Capture - 0xc3):");
	print("  force_csi_on()   - Ativar forced capture");
	print("  force_csi_off() - Desativar forced");
	print("");
	print("PATCH 1007 (Combined - Sounding+Timer):");
	print("  combined_on()    - Ativar modo combinado");
	print("  combined_off()  - Desativar modo");
	print("");
	print("OUTROS:");
	print("  test_with_mac(mac) - Capture com MAC especifico");
	print("  check_logs()     - Ver logs do driver");
	print("  help()          - Mostrar menu");
	print("");
	print("Exemplo de uso:");
	print("  csi_basic_on()");
	print("  // verificar dmesg");
	print("  check_logs()");
	print("");
}

print("CSI Test UC carregado!");
print("Digite help() para ver os comandos.\n");