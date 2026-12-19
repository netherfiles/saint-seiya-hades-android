Slot dos drivers RADV embutidos (integracao com o runtime).

Nesta rodada (casca do launcher) nenhum binario de driver vai dentro do APK:
o seletor apenas grava a escolha em /sdcard/CDZHades/cdz-options.txt
(driver=system | radv_cc87fdf | radv_1fb017b).

Quando o nativo entrar, reaproveitar do Revelations 2:
- radv-1fb017b.zip (meta.json + vulkan.radeon.so + NOTICE.txt), opcao
  EXPERIMENTAL, nunca padrao ate prova visual no S24 FE;
- RADV cc87fdf estavel como padrao/rollback;
- loader privado + hook, com fallback pro driver do sistema na mesma
  abertura se o carregamento falhar, motivo no log.
