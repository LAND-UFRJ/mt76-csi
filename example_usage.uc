#!/usr/bin/ucode

import {
    enable_csi_collection,
    add_static_device,
    remove_static_device,
    enable_force_mode,
    disable_csi,
    monitor_csi,
    process_csi_data
} from 'csi_export';

print("=== Exemplo de Uso do CSI Export ===\n\n");

print("// 1. Iniciar coleta em phy0 (2.4GHz) e phy1 (5GHz)\n");
print("enable_csi_collection('phy0');\n");
print("enable_csi_collection('phy1');\n\n");

print("// 2. Adicionar dispositivo estático (ESP32)\n");
print("add_static_device('phy0', '30:ed:a0:bf:80:fc');\n\n");

print("// 3. Adicionar mais dispositivos\n");
print("add_static_device('phy0', 'a4:b0:39:ba:73:2e');\n");
print("add_static_device('phy1', '64:1b:2f:68:a5:e3'); // S23\n\n");

print("// 4. Ativar modo força (opcional, para coleta bruta)\n");
print("enable_force_mode('phy0', 10); // 10ms = 100Hz\n\n");

print("// 5. Monitorar dados CSI\n");
print("monitor_csi('phy0', function(data) {\n");
print("    process_csi_data(data);\n");
print("});\n\n");

print("// 6. Remover dispositivo\n");
print("remove_static_device('phy0', '30:ed:a0:bf:80:fc');\n\n");

print("// 7. Parar coleta\n");
print("disable_csi('phy0');\n");
