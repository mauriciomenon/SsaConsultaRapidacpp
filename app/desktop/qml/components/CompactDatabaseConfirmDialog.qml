// Shared confirmation dialog for database compaction (Manutencao menu and Preferencias > Outros).
pragma ComponentBehavior: Bound

import SsaConsultaRapida

WorkflowConfirmDialog {
    titleText: "Compactar banco"
    messageText: "Reescreve os arquivos do banco para ocupar menos espaço. Nenhum dado é apagado."
    acceptText: "Compactar"
}
