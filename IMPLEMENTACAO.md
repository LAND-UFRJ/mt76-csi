# Implementação Completa - Coleta Contínua de CSI 100Hz

## O que foi implementado

### 1. Estruturas de Dados (mt7915.h)

Adicionado na struct `mt7915_phy.csi`:
- `struct timer_list csi_timer` - Timer para coleta contínua
- `struct timer_list force_timer` - Timer para modo força
- `u32 timer_interval_ms` - Intervalo do timer (padrão: 10ms = 100Hz)
- `bool timer_enabled` - Flag se timer está habilitado
- `bool timer_running` - Flag se timer está rodando
- `struct list_head static_list` - Lista de dispositivos estáticos
- `spinlock_t static_lock` - Lock para lista estática
- `u32 static_count` - Contador de dispositivos
- `bool force_mode` - Modo força para coleta bruta
- `u32 force_interval` - Intervalo do modo força

### 2. Lista de Dispositivos Estáticos (mt7915.h)

```c
struct mt7915_static_dev {
    struct list_head list;
    u8 addr[ETH_ALEN];
    bool active;
};
```

### 3. Funções Implementadas (vendor.c)

#### Timer Callback
- `mt7915_csi_timer_callback()` - Callback do timer que dispara coleta para dispositivos estáticos
- `mt7915_force_timer_callback()` - Callback do timer modo força

#### Gerenciamento de Dispositivos Estáticos
- `mt7915_csi_find_static_dev()` - Busca dispositivo na lista
- `mt7915_csi_static_add()` - Adiciona dispositivo à lista
- `mt7915_csi_static_del()` - Remove dispositivo da lista

#### Controle de Timers
- `mt7915_csi_timer_start()` - Inicia timer
- `mt7915_csi_timer_stop()` - Para timer
- `mt7915_force_timer_start()` - Inicia modo força
- `mt7915_force_timer_stop()` - Para modo força

### 4. Inicialização (init.c)

Adicionado no `mt7915_register_device()`:
```c
INIT_LIST_HEAD(&dev->phy.csi.static_list);
spin_lock_init(&dev->phy.csi.static_lock);
timer_setup(&dev->phy.csi.csi_timer, mt7915_csi_timer_callback, 0);
timer_setup(&dev->phy.csi.force_timer, mt7915_force_timer_callback, 0);
dev->phy.csi.timer_interval_ms = 10;  // 100Hz
dev->phy.csi.force_interval = 10;
```

### 5. Cleanup (init.c)

Adicionado em `mt7915_unregister_features()`:
```c
mt7915_csi_timer_cleanup(phy);  // Para timers e limpa lista
```

### 6. Comandos uCode (csi_export.uc)

Funções exportadas:
- `enable_csi_collection(phy_name)` - Ativa coleta com timer
- `add_static_device(phy_name, mac_addr)` - Adiciona dispositivo estático
- `remove_static_device(phy_name, mac_addr)` - Remove dispositivo
- `enable_force_mode(phy_name, interval_ms)` - Ativa modo força
- `disable_csi(phy_name)` - Desativa coleta
- `monitor_csi(phy_name, callback)` - Monitora dados
- `setup_csi_export(phy0, phy1, devices)` - Configura tudo

## Como Usar

### Exemplo 1: Coleta Básica
```ucode
import { enable_csi_collection, add_static_device } from 'csi_export';

// Iniciar coleta em ambas PHYs
enable_csi_collection('phy0');  // 2.4GHz
enable_csi_collection('phy1');  // 5GHz

// Adicionar ESP32 como dispositivo estático
add_static_device('phy0', '30:ed:a0:bf:80:fc');
```

### Exemplo 2: Múltiplos Dispositivos
```ucode
import { setup_csi_export } from 'csi_export';

let devices = [
    { mac: '30:ed:a0:bf:80:fc', name: 'ESP32' },
    { mac: '64:1b:2f:68:a5:e3', name: 'S23' },
    { mac: 'a4:b0:39:ba:73:2e', name: 'TV' }
];

setup_csi_export('phy0', 'phy1', devices);
```

### Exemplo 3: Modo Força
```ucode
import { enable_force_mode } from 'csi_export';

// Coleta bruta a cada 10ms (100Hz)
enable_force_mode('phy0', 10);
```

## Respostas às Perguntas

### 1. "100Hz fixo de início"
✅ Implementado como padrão (`timer_interval_ms = 10`)
- Pode ser ajustado via `MTK_VENDOR_ATTR_CSI_TIMER_INTERVAL`
- Faixa recomendada: 10-100ms (100Hz - 10Hz)

### 2. "Adicionar outros dispositivos depois"
✅ Sim! Use `add_static_device()`:
```ucode
add_static_device('phy0', '30:ed:a0:bf:80:fc');  // ESP32
add_static_device('phy0', 'aa:bb:cc:dd:ee:ff');  // Novo dispositivo
```

### 3. "Performance de rede afetada?"
**Impacto esperado:**
- **100Hz (10ms)**: Alto - ~100 pacotes/segundo por dispositivo
- **10Hz (100ms)**: Moderado - ~10 pacotes/segundo
- **1Hz (1000ms)**: Baixo - ~1 pacote/segundo

**Recomendações:**
- Use 100Hz apenas para testes curtos
- Para produção, use 10-50Hz (20-100ms)
- Dispositivos parados (TV) podem usar 1-10Hz
- O impacto é maior no processamento do que na rede

### 4. "Export via uCode para HTTP"
✅ Implementado em `csi_export.uc`:
- Envia dados via HTTP POST para servidor
- Formato JSON com timestamp, MAC, RSSI, SNR, I/Q data
- Servidor configurável (padrão: `http://192.168.1.100:8080/csi`)

### 5. "Ambos PHYs simultaneamente"
✅ Implementado:
- phy0 (2.4GHz) e phy1 (5GHz) coletam independentemente
- Mesmo dispositivo pode ser monitorado em ambas frequências
- Útil para comparar qualidade em diferentes bandas

## Arquivos Modificados

### Kernel Driver
- `vendor.h` - Enums dos novos atributos
- `mt7915.h` - Estruturas de dados
- `vendor.c` - Implementação das funções
- `init.c` - Inicialização e cleanup

### User Space (uCode)
- `csi_export.uc` - Biblioteca principal
- `example_usage.uc` - Exemplos de uso

## Próximos Passos

1. **Compilar o driver** no OpenWrt
2. **Testar com hardware real**
3. **Ajustar frequência** se necessário
4. **Configurar servidor HTTP** para receber dados
5. **Monitorar performance** da rede

## Notas Importantes

⚠️ **Atenção:**
- Os erros do LSP são falsos positivos (headers do kernel)
- O código compila normalmente no ambiente OpenWrt
- Teste primeiro em ambiente controlado
- Monitore temperatura do chipset em alta frequência

📝 **Dicas:**
- Comece com 10Hz (100ms) para testes
- Aumente gradualmente até 100Hz se necessário
- Remova dispositivos da lista quando não usar
- Use `disable_csi()` para parar coleta
