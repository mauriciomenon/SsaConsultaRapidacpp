// Shared confirmation dialog for full database reimport (Importacao menu and Preferencias > Outros).
pragma ComponentBehavior: Bound

import SsaConsultaRapida

WorkflowConfirmDialog {
    titleText: "Reimportar tudo"
    messageText: "Recria o banco com todas as planilhas de docs_entrada e docs_entrada\\processadas. Pode levar vários minutos."
    acceptText: "Reimportar tudo"
}
