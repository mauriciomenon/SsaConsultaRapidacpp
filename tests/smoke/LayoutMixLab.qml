// Second page of the layout study (owner 2026-12-03): splits that mix the details column of
// option B with the filter drawer of option C, with the SAM browser of the program open, and
// splits that join details, filters and indicators in one pane. Drawn by LayoutLab.qml.
import QtQuick

LayoutLab {
    heading: "11. Mistas de B e C com o navegador do SAM (janela de 1580 por 940, em escala)"
    // Main.qml gives the SAM page half the window (samColumn) and hides the filter panel.
    schemes: [
        {
            "key": "today",
            "title": "Hoje, com o SAM aberto",
            "note": "O SAM toma a metade direita; os filtros somem e os detalhes ficam sob a tabela.",
            "panes": [
                {
                    "kind": "table",
                    "x": 0,
                    "y": 0,
                    "w": 775,
                    "h": 392
                },
                {
                    "kind": "details",
                    "x": 0,
                    "y": 402,
                    "w": 775,
                    "h": 320
                },
                {
                    "kind": "sam",
                    "x": 782,
                    "y": 0,
                    "w": 782,
                    "h": 722
                }
            ]
        },
        {
            "key": "f",
            "title": "F. B + C: detalhes na lateral, filtros em gaveta",
            "note": "Sem o SAM. Tabela alta; os filtros abrem pelo botao, por cima dela; os indicadores ficam numa faixa baixa, sempre a vista.",
            "panes": [
                {
                    "kind": "table",
                    "x": 0,
                    "y": 0,
                    "w": 1136,
                    "h": 644
                },
                {
                    "kind": "indicators",
                    "x": 0,
                    "y": 652,
                    "w": 1136,
                    "h": 70
                },
                {
                    "kind": "details",
                    "x": 1144,
                    "y": 0,
                    "w": 420,
                    "h": 722
                },
                {
                    "kind": "drawer",
                    "x": 716,
                    "y": 0,
                    "w": 420,
                    "h": 644
                }
            ]
        },
        {
            "key": "g",
            "title": "G. F com o SAM aberto",
            "note": "O SAM entra na lateral, com os detalhes embaixo dele. A tabela perde largura, nao linhas, e os filtros continuam na gaveta.",
            "panes": [
                {
                    "kind": "table",
                    "x": 0,
                    "y": 0,
                    "w": 774,
                    "h": 644
                },
                {
                    "kind": "indicators",
                    "x": 0,
                    "y": 652,
                    "w": 774,
                    "h": 70
                },
                {
                    "kind": "sam",
                    "x": 782,
                    "y": 0,
                    "w": 782,
                    "h": 480
                },
                {
                    "kind": "details",
                    "x": 782,
                    "y": 488,
                    "w": 782,
                    "h": 234
                },
                {
                    "kind": "drawer",
                    "x": 354,
                    "y": 0,
                    "w": 420,
                    "h": 644
                }
            ]
        },
        {
            "key": "h",
            "title": "H. F com o SAM em aba da lateral",
            "note": "O SAM divide a lateral com os detalhes, um de cada vez. A tabela nao encolhe quando o SAM abre.",
            "panes": [
                {
                    "kind": "table",
                    "x": 0,
                    "y": 0,
                    "w": 1036,
                    "h": 644
                },
                {
                    "kind": "indicators",
                    "x": 0,
                    "y": 652,
                    "w": 1036,
                    "h": 70
                },
                {
                    "kind": "tabs",
                    "label": "Detalhes | SAM",
                    "x": 1044,
                    "y": 0,
                    "w": 520,
                    "h": 722
                },
                {
                    "kind": "drawer",
                    "x": 616,
                    "y": 0,
                    "w": 420,
                    "h": 644
                }
            ]
        },
        {
            "key": "i",
            "title": "I. Lateral unica com abas",
            "note": "Detalhes, SAM, Filtros e Indicadores juntos na lateral, um de cada vez. A tabela fica com a altura toda.",
            "panes": [
                {
                    "kind": "table",
                    "x": 0,
                    "y": 0,
                    "w": 1036,
                    "h": 722
                },
                {
                    "kind": "tabs",
                    "label": "Detalhes | SAM | Filtros | Indicadores",
                    "x": 1044,
                    "y": 0,
                    "w": 520,
                    "h": 722
                }
            ]
        },
        {
            "key": "j",
            "title": "J. SAM a direita, faixa de baixo com abas",
            "note": "Como hoje com o SAM, mas detalhes, filtros e indicadores dividem a faixa de baixo: os filtros nao somem.",
            "panes": [
                {
                    "kind": "table",
                    "x": 0,
                    "y": 0,
                    "w": 774,
                    "h": 474
                },
                {
                    "kind": "tabs",
                    "x": 0,
                    "y": 482,
                    "w": 774,
                    "h": 240
                },
                {
                    "kind": "sam",
                    "x": 782,
                    "y": 0,
                    "w": 782,
                    "h": 722
                }
            ]
        }
    ]
}
