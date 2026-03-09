# Status do Suporte CSI - MT7981 (Cudy WR3000v1) - 12/02/2026

## Progresso Atual
- **Logs de Debug Adicionados**: 
    - `mt7915/vendor.c`: Log detalhado dos parâmetros Netlink recebidos.
    - `mt7915/mcu.c`: Log em `mt7915_mcu_set_csi` para confirmar envio de comandos ao firmware.
    - `mt7915/mcu.c`: Log em `mt7915_mcu_report_csi` para confirmar o recebimento e processamento de dados CSI vindos do MCU.
- **Patch v2 Limpo**: O arquivo `1003-mt7915-csi-support-v2.patch` foi regenerado contendo apenas as alterações de código (sem arquivos de log ou patches antigos no stage do git).
- **Ambiente de Compilação**: Identificado erro de ferramentas de host (`libdeflate-gzip`). O processo foi pausado na fase de `make tools/install` e `make toolchain/install`.

## Estrutura do Patch (v2)
- Ativação do comando MCU `0xc2` (CSI_CTRL).
- Implementação do handler para o evento MCU `0xc2` (CSI_REPORT).
- Interface Vendor NL80211 para controle via user-space.
- Memória alocada dinamicamente para buffers de CSI com limite de segurança (`CSI_MAX_BUF_NUM`).

## Próximos Passos
1. **Finalizar Host Tools**: Concluir `make tools/install` e `make toolchain/install` no diretório do OpenWrt.
2. **Sincronizar Patch**: Copiar `1003-mt7915-csi-support-v2.patch` para `package/kernel/mt76/patches/` no diretório do OpenWrt.
3. **Compilação**:
    - `make package/kernel/mt76/clean`
    - `make package/kernel/mt76/compile V=s`
4. **Flash e Teste**: 
    - Carregar a nova firmware.
    - Monitorar `dmesg` ao enviar comandos vendor para validar o fluxo: `Vendor -> Driver -> MCU -> Driver`.

## Observações de Segurança
- Sempre verificar se `iw-full` está selecionado no `menuconfig` para suportar os comandos vendor.
- O patch antigo (`v1`) foi removido para evitar conflitos.
