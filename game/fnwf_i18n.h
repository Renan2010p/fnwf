/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — translations.
 *
 * Strings are an enum (a typo is a compile error, not a missing key at run
 * time). The table lives in fnwf_i18n.c as an X-macro with one column per
 * language. Templates use %s / %d and are expanded with vg_fmt_template().
 */
#ifndef FNWF_I18N_H
#define FNWF_I18N_H

#include "vg_base.h"

typedef enum fnwf_lang { LANG_PT = 0, LANG_EN, LANG_COUNT } fnwf_lang;

#define FNWF_STRINGS(X)                                                                                       \
    /* menu */                                                                                                \
    X(S_NEW_GAME, "NOVO JOGO", "NEW GAME")                                                                    \
    X(S_CONTINUE, "CONTINUAR", "CONTINUE")                                                                    \
    X(S_RESUME_NIGHT, "RETOMAR NOITE SALVA", "RESUME SAVED NIGHT")                                            \
    X(S_NIGHT, "Noite", "Night")                                                                              \
    X(S_NIGHT_UP, "NOITE", "NIGHT")                                                                           \
    X(S_MORE, "MAIS...", "MORE...")                                                                           \
    X(S_EXTRAS, "EXTRAS", "EXTRAS")                                                                           \
    X(S_CUSTOM_NIGHT, "NOITE CUSTOM", "CUSTOM NIGHT")                                                         \
    X(S_ARCADE, "ARCADE", "ARCADE")                                                                           \
    X(S_ACHIEVEMENTS, "CONQUISTAS", "ACHIEVEMENTS")                                                           \
    X(S_OPTIONS, "OPÇÕES", "OPTIONS")                                                                         \
    X(S_QUIT, "SAIR", "QUIT")                                                                                 \
    X(S_BACK, "VOLTAR", "BACK")                                                                               \
    X(S_CLASSIC_EDITION, "CLASSIC EDITION", "CLASSIC EDITION")                                                \
    X(S_HINT_MENU, "SELECIONAR", "SELECT")                                                                    \
    X(S_HINT_CONFIRM, "CONFIRMAR", "CONFIRM")                                                                 \
    X(S_HINT_BACK, "VOLTAR", "BACK")                                                                          \
    X(S_HINT_CHANGE, "ALTERAR", "CHANGE")                                                                     \
    X(S_HINT_TAB, "ABA", "TAB")                                                                               \
    /* options */                                                                                             \
    X(S_OPT_LANGUAGE, "Idioma", "Language")                                                                   \
    X(S_OPT_LANGUAGE_VALUE, "Português", "English")                                                           \
    X(S_OPT_FULLSCREEN, "Tela cheia", "Fullscreen")                                                           \
    X(S_OPT_RESOLUTION, "Resolução", "Resolution")                                                            \
    X(S_OPT_VSYNC, "VSync", "VSync")                                                                          \
    X(S_OPT_MASTER, "Volume geral", "Master volume")                                                          \
    X(S_OPT_SFX, "Efeitos sonoros", "Sound effects")                                                          \
    X(S_OPT_MUSIC, "Música e ambiente", "Music & ambience")                                                   \
    X(S_OPT_QUALITY, "Qualidade", "Quality")                                                                  \
    X(S_OPT_HIGH, "Alta", "High")                                                                             \
    X(S_OPT_LOW, "Baixa", "Low")                                                                              \
    X(S_OPT_FPS, "Mostrar FPS", "Show FPS")                                                                   \
    X(S_OPT_FLASHES, "Reduzir flashes", "Reduce flashing")                                                    \
    X(S_OPT_SHAKE, "Tremor de tela", "Screen shake")                                                          \
    X(S_ON, "LIGADO", "ON")                                                                                   \
    X(S_OFF, "DESLIGADO", "OFF")                                                                              \
    /* hud */                                                                                                 \
    X(S_AM, "AM", "AM")                                                                                       \
    X(S_POWER_LEFT, "Energia: %d%%", "Power left: %d%%")                                                      \
    X(S_POWER_INF, "Energia: ∞", "Power left: ∞")                                                            \
    X(S_USAGE, "Uso:", "Usage:")                                                                              \
    X(S_OXYGEN, "OXIGÊNIO", "OXYGEN")                                                                         \
    X(S_DOOR, "PORTA", "DOOR")                                                                                \
    X(S_LIGHT, "LUZ", "LIGHT")                                                                                \
    X(S_MASK, "MÁSCARA", "MASK")                                                                              \
    X(S_MONITOR, "MONITOR", "MONITOR")                                                                        \
    X(S_CLOSE, "FECHAR", "CLOSE")                                                                             \
    X(S_YOU, "VOCÊ", "YOU")                                                                                   \
    X(S_REC, "REC", "REC")                                                                                    \
    X(S_NO_SIGNAL, "SEM SINAL", "NO SIGNAL")                                                                  \
    X(S_COVE_EMPTY, "CORTINA FECHADA", "CURTAIN CLOSED")                                                                         \
    X(S_COVE_1, "ALGO SE MEXE...", "RUSTLING...")                                                             \
    X(S_COVE_2, "ESPIANDO...", "PEEKING...")                                                                  \
    X(S_COVE_3, "SAIU!", "GONE!")                                                                             \
    X(S_OUT_OF_ORDER, "FORA DE SERVIÇO", "OUT OF ORDER")                                                      \
    X(S_ARCADE_TIME, "TEMPO", "TIME")                                                                         \
    X(S_ARCADE_LEVEL, "NÍVEL", "LEVEL")                                                                       \
    X(S_ARCADE_BEST, "RECORDE", "BEST")                                                                       \
    X(S_ARCADE_OVER, "VOCÊ DUROU", "YOU LASTED")                                                              \
    X(S_SECRET_MODE, "MODO DITADOR", "DICTATOR MODE")                                                         \
    /* pause */                                                                                               \
    X(S_PAUSED, "PAUSADO", "PAUSED")                                                                          \
    X(S_RESUME, "CONTINUAR", "RESUME")                                                                        \
    X(S_RESTART_NIGHT, "REINICIAR NOITE", "RESTART NIGHT")                                                    \
    X(S_SAVE_QUIT, "SALVAR E SAIR", "SAVE & QUIT")                                                            \
    X(S_QUIT_MENU, "SAIR PARA O MENU", "QUIT TO MENU")                                                        \
    /* camera names */                                                                                        \
    X(S_CAM_STAGE, "Palco", "Show Stage")                                                                     \
    X(S_CAM_DINING, "Salão", "Dining Area")                                                                   \
    X(S_CAM_BACKSTAGE, "Bastidores", "Backstage")                                                             \
    X(S_CAM_COVE, "Toca do Sonk", "Sonk Cove")                                                                \
    X(S_CAM_WEST_HALL, "Corredor Oeste", "West Hall")                                                         \
    X(S_CAM_WEST_CORNER, "Canto Oeste", "West Corner")                                                        \
    X(S_CAM_SUPPLY, "Depósito", "Supply Closet")                                                              \
    X(S_CAM_EAST_HALL, "Corredor Leste", "East Hall")                                                         \
    X(S_CAM_EAST_CORNER, "Canto Leste", "East Corner")                                                        \
    X(S_CAM_VENT, "Ventilação", "Ventilation")                                                                \
    /* screens */                                                                                             \
    X(S_WARNING_TITLE, "AVISO", "WARNING")                                                                    \
    X(S_WARNING_1, "Este jogo contém luzes piscantes, ruídos altos", "This game contains flashing lights, loud noises") \
    X(S_WARNING_2, "e muitos sustos.", "and many jumpscares.")                                                \
    X(S_WARNING_3, "NÃO JOGUE se você tiver epilepsia ou for sensível", "DO NOT PLAY if you have epilepsy or are sensitive") \
    X(S_WARNING_4, "a sustos repentinos.", "to sudden frights.")                                              \
    X(S_WARNING_5, "Há uma opção para reduzir flashes em Opções.", "You can reduce flashing in Options.")      \
    X(S_PRESENTS, "apresenta", "presents")                                                                    \
    X(S_LOADING, "Carregando...", "Loading...")                                                               \
    X(S_PRESS_ANY, "Pressione qualquer tecla...", "Press any key...")                                         \
    X(S_NIGHT_COMPLETE, "%s COMPLETA!", "%s COMPLETE!")                                                       \
    X(S_GAME_OVER, "FIM DE JOGO", "GAME OVER")                                                                \
    X(S_STORY_SKIP, "ENTER — avançar", "ENTER — next")                                                        \
    X(S_STORY_START, "ENTER — começar a noite", "ENTER — start the night")                                    \
    X(S_STORY_SKIP_PAD, "Ⓐ avançar", "Ⓐ next")                                                                \
    X(S_DISCORD_SERVER, "Máfia dos Tabacudos", "Mafia of Tabacudos")                                          \
    X(S_CHAN_GENERAL, "# geral", "# general")                                                                 \
    X(S_CHAN_ANNOUNCE, "# avisos", "# announcements")                                                         \
    X(S_CHAN_SECURITY, "# segurança", "# security")                                                           \
    X(S_CHAN_CAMERAS, "# câmeras", "# cameras")                                                               \
    X(S_CHAT_INPUT, "Conversar em #segurança", "Message #security")                                           \
    X(S_TYPING, "%s está digitando...", "%s is typing...")                                                    \
    /* custom night */                                                                                        \
    X(S_CUSTOM_HELP, "W/S ou ↑/↓ ajustar IA · A/D trocar · ENTER começar", "W/S or ↑/↓ adjust AI · A/D switch · ENTER start") \
    X(S_READY, "PRONTO", "READY")                                                                             \
    X(S_PRESET, "PREDEFINIÇÃO", "PRESET")                                                                     \
    X(S_PRESET_CUSTOM, "Personalizada", "Custom")                                                             \
    X(S_PRESET_1, "BUAAA", "BUAAA")                                                                           \
    X(S_PRESET_2, "E pq vejemos", "E pq vejemos")                                                             \
    X(S_PRESET_3, "Não força a barra", "Don't push it")                                                       \
    X(S_PRESET_SECRET, "Não me chame de ditador", "Don't call me a dictator")                                 \
    X(S_CODE_UNLOCKED, "CÓDIGO ACEITO", "CODE ACCEPTED")                                                      \
    /* extras */                                                                                              \
    X(S_TAB_CAST, "ANIMATRÔNICOS", "ANIMATRONICS")                                                            \
    X(S_TAB_CREDITS, "CRÉDITOS", "CREDITS")                                                                   \
    X(S_TAB_CHEATS, "MODIFICADORES", "MODIFIERS")                                                             \
    X(S_TAB_ACHIEVEMENTS, "CONQUISTAS", "ACHIEVEMENTS")                                                       \
    X(S_CHEAT_POWER, "Energia infinita", "Infinite power")                                                    \
    X(S_CHEAT_FAST, "Noites rápidas (2x)", "Fast nights (2x)")                                                \
    X(S_CHEAT_NOTE, "Modificadores não liberam conquistas.", "Modifiers don't unlock achievements.")          \
    X(S_CREATED_BY, "Criado e dirigido por", "Created and directed by")                                       \
    X(S_ENGINE_BY, "Motor Vigia · C99 freestanding", "Vigia engine · freestanding C99")                       \
    X(S_ALL_ORIGINAL, "Arte, sons e fonte originais, gerados por código.", "Original art, sound and font, all generated by code.") \
    X(S_LICENSE, "Software livre sob a GPL-3.0-or-later", "Free software under the GPL-3.0-or-later")         \
    X(S_LOCKED, "BLOQUEADA", "LOCKED")                                                                        \
    X(S_UNLOCKED, "Conquista desbloqueada!", "Achievement unlocked!")                                         \
    X(S_CEDRO_DESC, "O chefão da máfia. Observa da cortina e ataca pelo corredor esquerdo. Charuto sempre aceso.", \
      "The Mafia boss. Watches from the curtains and strikes from the left hall. Cigar always lit.")          \
    X(S_ESER_DESC, "O braço direito. Rápido e atento, prefere a porta direita.",                              \
      "The enforcer. Fast and watchful, he prefers the right door.")                                          \
    X(S_ALICE_DESC, "A hacker do grupo. Usa os dutos de ventilação para te cercar. Use a máscara.",           \
      "The group's hacker. Uses the vents to corner you. Wear the mask.")                                     \
    X(S_SONK_DESC, "O corredor da Toca. Odeia ser observado; se esquecido, dispara pelo corredor oeste.",     \
      "The Cove's sprinter. Hates being watched; forget him and he dashes down the west hall.")               \
    X(S_RENAN_DESC, "O segurança. Herói local, curioso demais para o próprio bem.",                           \
      "The night guard. Local hero, too curious for his own good.")                                           \
    /* achievements */                                                                                        \
    X(S_ACH_N1, "Pela Primeira Vez", "The First Step")                                                        \
    X(S_ACH_N1_D, "Sobreviva à primeira noite.", "Survive the first night.")                                  \
    X(S_ACH_N5, "Mestre da Máfia", "Mafia Master")                                                            \
    X(S_ACH_N5_D, "Sobreviva às 5 noites principais.", "Complete the 5-night contract.")                      \
    X(S_ACH_N6, "Sem Saída", "Overtime")                                                                      \
    X(S_ACH_N6_D, "Sobreviva à brutal Noite 6.", "Survive the brutal Night 6.")                               \
    X(S_ACH_N7, "Cérebro de Aço", "Absolute Legend")                                                          \
    X(S_ACH_N7_D, "Vença o desafio 20/20/20/20.", "Beat the 20/20/20/20 challenge.")                          \
    X(S_ACH_DARK, "Por Um Fio", "By a Thread")                                                                \
    X(S_ACH_DARK_D, "Chegue às 6 AM no escuro, sem energia.", "Reach 6 AM in the dark, out of power.")        \
    X(S_ACH_ARCADE, "Fliperama", "High Score")                                                                \
    X(S_ACH_ARCADE_D, "Sobreviva 5 minutos no Arcade.", "Survive 5 minutes in Arcade.")                       \
    X(S_ACH_CODE, "Hacker", "Hacker")                                                                         \
    X(S_ACH_CODE_D, "Descubra o código secreto.", "Find the secret code.")                                    \
    X(S_ACH_DICTATOR, "Ditador", "Dictator")                                                                  \
    X(S_ACH_DICTATOR_D, "Vença o modo 40/40/40/40.", "Beat 40/40/40/40 mode.")                                \
    /* loading tips */                                                                                        \
    X(S_TIP_1, "DICA: Use a luz para verificar os corredores.", "TIP: Use the light to check the hallways.")  \
    X(S_TIP_2, "DICA: O Eser aparece nas câmeras, mas é rápido.", "TIP: Eser shows up on camera, but he's fast.") \
    X(S_TIP_3, "DICA: Se a Alice estiver na ventilação, use a máscara.", "TIP: If Alice is in the vents, wear the mask.") \
    X(S_TIP_4, "DICA: Economize energia. A noite é longa.", "TIP: Save power. The night is long.")            \
    X(S_TIP_5, "DICA: Portas e luzes só gastam energia ligadas.", "TIP: Doors and lights only drain power while on.") \
    X(S_TIP_6, "DICA: O Cedro ataca pelo lado esquerdo.", "TIP: Cedro attacks from the left side.")           \
    X(S_TIP_7, "DICA: O Sonk odeia ser observado.", "TIP: Sonk hates being watched.")                         \
    X(S_TIP_8, "DICA: O Eser ataca pelo lado direito.", "TIP: Eser attacks from the right side.")             \
    X(S_TIP_9, "DICA: Ouça os passos. Eles vêm do lado de quem se aproxima.", "TIP: Listen to footsteps. They come from the side that's approaching.") \
    X(S_TIP_10, "DICA: A máscara gasta oxigênio. Respire entre as visitas.", "TIP: The mask uses oxygen. Breathe between visits.") \
    X(S_TIP_11, "CURIOSIDADE: A pizzaria foi fechada 3 vezes pela vigilância sanitária.", "FUN FACT: The pizzeria was shut down 3 times by health inspectors.") \
    X(S_TIP_12, "CURIOSIDADE: Dizem que o gerador é movido a coxinha.", "FUN FACT: They say the generator runs on coxinhas.") \
    /* endings */                                                                                             \
    X(S_NEWS_NAME, "A GAZETA DOS TABACUDOS", "THE TABACUDOS GAZETTE")                                         \
    X(S_NEWS_LOSS_H1, "SEGURANÇA", "NIGHT GUARD")                                                             \
    X(S_NEWS_LOSS_H2, "DESAPARECIDO", "REPORTED MISSING")                                                     \
    X(S_NEWS_LOSS_BODY, "As autoridades investigam o desaparecimento de um segurança na pizzaria da Máfia dos Tabacudos. O incidente ocorreu durante a %s. O estabelecimento continua funcionando normalmente.", \
      "Authorities are investigating the disappearance of a night guard at the Mafia of Tabacudos pizzeria. The incident happened during %s. Business continues as usual.") \
    X(S_NEWS_WIN_H1, "PIZZARIA FECHADA!", "PIZZERIA SHUT DOWN!")                                              \
    X(S_NEWS_WIN_H2, "ESQUEMA DE CORRUPÇÃO REVELADO", "CORRUPTION SCHEME EXPOSED")                            \
    X(S_NEWS_WIN_BODY, "O ex-segurança Renan Lucas entregou hoje às autoridades uma série de logs confidenciais do Discord que comprovam que a Pizzaria era um centro de operações clandestinas da Máfia. O 'Big Boss' Cedro e seus cúmplices fugiram antes da chegada da polícia... Renan Lucas recebeu o título de herói local.", \
      "Former night guard Renan Lucas today handed authorities a series of confidential Discord logs proving the Pizzeria was a hub of clandestine Mafia operations. 'Big Boss' Cedro and his accomplices fled before the police arrived... Renan Lucas was named a local hero.") \
    X(S_PAY_SERVICES, "PAGAMENTO DE SERVIÇOS", "SERVICE PAYMENT")                                             \
    X(S_PAY_TO, "PAGUE-SE POR ESTE CHEQUE A:", "PAY TO THE ORDER OF:")                                        \
    X(S_PAY_DATE, "DATA:", "DATE:")                                                                           \
    X(S_PAY_SIGNED, "Assinado:", "Signed:")                                                                   \
    X(S_PAY_CONGRATS, "PARABÉNS POR SOBREVIVER ÀS 5 NOITES!", "CONGRATULATIONS ON FINISHING YOUR CONTRACT!")  \
    X(S_PAY_OVERTIME, "HORA EXTRA — NOITE 6", "OVERTIME — NIGHT 6")                                           \
    X(S_PAY_AMOUNT, "R$ 1.621,00", "R$ 1,621.00")                                                             \
    X(S_PAY_AMOUNT_OT, "R$ 1.621,50", "R$ 1,621.50")                                                          \
    X(S_COMPANY, "MÁFIA BRASILEIRA DOS TABACUDOS", "MAFIA OF TABACUDOS BRAZIL")                               \
    /* story */                                                                                               \
    X(S_N1_M0, "Fala Renan! Tranquilo?", "Hey Renan! How's it going?")                                        \
    X(S_N1_M1, "Boy, a Máfia Brasileira dos Tabacudos tá expandindo os negócios. Abrimos a Pizzaria e precisamos de alguém de confiança.", \
      "Boy, the Mafia of Tabacudos is expanding. We opened the Pizza place and need someone we can trust.")   \
    X(S_N1_M2, "O turno é da meia-noite às seis. O pagamento é bom, mas o lugar é meio... 'ativo' demais à noite.", \
      "The shift is midnight to six. Pay is good, but the place is a bit... 'active' at night.")              \
    X(S_N1_M3, "Opa, se tá pagando bem, eu tô dentro! O que pode dar errado numa pizzaria?",                  \
      "Oh, if it pays well, I'm in! What could go wrong at a pizzeria?")                                      \
    X(S_N1_M4, "Hahaha é esse o espírito! Já te dei cargo de Segurança aqui no server. Chega aí no canal #câmeras.", \
      "Hahaha that's the spirit! I gave you the Security role on the server. Join the #cameras channel.")     \
    X(S_N1_M5, "Escuta bem: Eu e o Eser... a gente gosta de testar a segurança. Sabe como é, treinamento da Máfia.", \
      "Listen carefully: Eser and I... we like to test security. You know, Mafia training.")                  \
    X(S_N1_M6, "Se a gente sumir do palco nas câmeras, é porque estamos indo te visitar.",                    \
      "If we vanish from the stage on the cameras, it's because we're coming to visit.")                      \
    X(S_N1_M7, "Pera, 'visitar'? Com essas fantasias enormes? Isso tá me cheirando a pegadinha.",             \
      "Wait, 'visit'? In those huge suits? This smells like a prank.")                                        \
    X(S_N1_M8, "Fica de olho nas luzes e portas. Se eu chegar na esquerda ou o Eser na direita, FECHA TUDO.", \
      "Keep an eye on the lights and doors. If I show up on the left or Eser on the right, CLOSE EVERYTHING.") \
    X(S_N1_M9, "Mas cuidado com a energia, o gerador da pizzaria é movido a coxinha e tá quase acabando.",    \
      "But watch the power, the pizzeria's generator runs on coxinhas and it's almost out.")                  \
    X(S_N1_M10, "Ah, e a Alice... ela não gosta muito do palco. Gosta de lugares apertados, tipo os dutos.",  \
      "Oh, and Alice... she doesn't like the stage much. She likes tight spaces, like the vents.")            \
    X(S_N1_M11, "Cedro... por que as vozes de vocês parecem tão metálicas? E por que esse lugar é tão escuro?", \
      "Cedro... why do your voices sound so metallic? And why is this place so dark?")                        \
    X(S_N1_M12, "Efeito colateral do 'business', Renanzin. Fica na sala, economiza luz e sobrevive até as 6. Se vc ganhar, tem bônus no salário mínimo!", \
      "Side effect of 'business', Renanzin. Stay in the room, save power, and survive until 6. If you make it, there's a bonus!") \
    X(S_N1_M13, "Salário mínimo (R$ 1621)? Agora sim virou um emprego sério. Vou nessa.",                     \
      "Minimum wage (R$ 1621)? Now it's a serious job. I'm in.")                                              \
    X(S_N2_M0, "Boa, você sobreviveu à primeira noite.", "Nice, you survived the first night.")               \
    X(S_N2_M1, "Não vou mentir, quase infartei umas cinco vezes.", "Not gonna lie, I almost had five heart attacks.") \
    X(S_N2_M2, "Hoje a gente vai pressionar mais. Eser já está aquecendo os circuitos.", "Tonight we push harder. Eser is already warming up his circuits.") \
    X(S_N2_M3, "Se ele vier rápido assim, eu vou ficar sem energia em meia hora.", "If he moves that fast, I'll run out of power in half an hour.") \
    X(S_N2_M4, "Usa as câmeras com calma. Porta só quando for certeza.", "Use the cameras calmly. Door only when you're sure.") \
    X(S_N2_M5, "E presta atenção nos passos. Eles entregam quem está perto.", "And listen to the footsteps. They give away who's close.") \
    X(S_N3_M0, "Noite 3. Agora o Sonk entrou no jogo.", "Night 3. Sonk is now in the game.")                  \
    X(S_N3_M1, "Mais um? Esse lugar tá virando arena.", "Another one? This place is becoming an arena.")      \
    X(S_N3_M2, "Ele começa na Toca e corre para a porta esquerda.", "He starts at the Cove and sprints to the left door.") \
    X(S_N3_M3, "Então tenho que olhar a câmera dele com frequência.", "So I need to check his camera often.") \
    X(S_N3_M4, "Isso. Se você ignorar por muito tempo, ele dispara sem aviso.", "Exactly. Ignore him for too long and he runs with no warning.") \
    X(S_N3_M5, "Maravilha. Vou sobreviver no puro reflexo.", "Great. I'll survive on pure reflex.")           \
    X(S_N4_M0, "Você tá indo longe demais, segurança.", "You're going too far, guard.")                       \
    X(S_N4_M1, "E vocês continuam tentando me derrubar toda noite.", "And you keep trying to take me down every night.") \
    X(S_N4_M2, "Na Noite 4, a Alice vai aparecer mais nos dutos.", "On Night 4, Alice will pressure the vents harder.") \
    X(S_N4_M3, "Se eu ouvir ruído de ventilação, já sei que ela está perto.", "If I hear vent noise, I know she's close.") \
    X(S_N4_M4, "Isso. E não esquece: sem energia, sem defesa.", "Right. And remember: no power, no defense.")  \
    X(S_N4_M5, "Entendi. Gestão de energia e sangue frio.", "Got it. Power management and cold blood.")       \
    X(S_N5_M0, "Chegamos na Noite 5. A principal.", "We've reached Night 5. The big one.")                    \
    X(S_N5_M1, "Se eu passar hoje, acabou meu contrato com vocês?", "If I make it tonight, is my contract over?") \
    X(S_N5_M2, "Acabou... em teoria.", "It's over... in theory.")                                             \
    X(S_N5_M3, "Resposta suspeita demais pro meu gosto.", "That's way too suspicious for my taste.")          \
    X(S_N5_M4, "Só segura até as 6 AM e pega seu cheque.", "Just hold out until 6 AM and grab your paycheck.") \
    X(S_N5_M5, "Fechado. Hoje ninguém me tira dessa sala.", "Deal. Tonight nobody gets me out of that office.") \
    X(S_N6_M0, "Renan... você ainda está aqui?", "Renan... are you still here?")                              \
    X(S_N6_M1, "O salário caiu na conta, Cedro. Mas eu vi coisas que não devia ter visto naquelas câmeras.", \
      "The salary hit my account, Cedro. But I saw things I wasn't supposed to see on those cameras.")        \
    X(S_N6_M2, "Você é curioso, né? A Máfia não gosta de curiosos. Mas se você quer tanto saber o que acontece na Noite 6...", \
      "You're curious, huh? The Mafia doesn't like curious people. But if you really want to know what happens on Night 6...") \
    X(S_N6_M3, "Esteja avisado: o Eser e a Alice não vão mais brincar. Eles estão furiosos.", "Be warned: Eser and Alice aren't playing anymore. They're furious.") \
    X(S_N6_M4, "Eu já entendi o jogo de vocês. Eu aceito o desafio. Vamos terminar isso.", "I get your game now. I accept the challenge. Let's finish this.") \
    X(S_N6_M5, "Então sobreviva. Se conseguir, talvez você descubra a verdade sobre a Pizzaria da Máfia.", "Then survive. If you do, maybe you'll learn the truth about the Mafia Pizzeria.") \
    X(S_N7_M0, "Então você quer brincar de Noite Custom?", "So you want to play Custom Night?")              \
    X(S_N7_M1, "Quero encerrar isso no modo mais difícil.", "I want to end this on the hardest mode.")        \
    X(S_N7_M2, "Digita o código certo e você vai ver o inferno da pizzaria.", "Type the right code and you'll see this place's hell mode.") \
    X(S_N7_M3, "Cedro, Eser, Alice e Sonk sem piedade. Sem rota segura.", "Cedro, Eser, Alice and Sonk with no mercy. No safe route.") \
    X(S_N7_M4, "Perfeito. Eu também não vou ter piedade.", "Perfect. I won't show mercy either.")             \
    X(S_N7_M5, "Então entra e prova que aguenta até as 6 AM.", "Then get in and prove you can hold out until 6 AM.") \
    X(S_T2_M0, "Eai mano! Sobreviveu! Parabéns pela primeira noite!", "Hey bro! You survived! Congrats on the first night!") \
    X(S_T2_M1, "Mas não relaxa não... a Noite 2 é mais agitada.", "But don't relax... Night 2 is more intense.") \
    X(S_T2_M2, "Eu e o Eser vamos nos mover mais rápido agora.", "Eser and I are gonna move faster now.")     \
    X(S_T2_M3, "Mais rápido?? Já tava difícil!", "Faster?? It was already hard enough!")                      \
    X(S_T2_M4, "Relaxa, você já sabe o esquema. Câmeras, portas, luzes.", "Chill, you know the deal. Cameras, doors, lights.") \
    X(S_T2_M5, "Só não gasta energia à toa. Boa sorte!", "Just don't waste power. Good luck!")                \
    X(S_T3_M0, "Duas noites! Tá ficando bom nisso hein!", "Two nights! You're getting good at this!")         \
    X(S_T3_M1, "A Noite 3 é onde começa a ficar sério de verdade.", "Night 3 is where it gets really serious.") \
    X(S_T3_M2, "A gente vai ficar bem mais agressivo agora...", "We're going to be much more aggressive now...") \
    X(S_T3_M3, "Vocês tão fazendo isso de propósito né?", "You're doing this on purpose, aren't you?")       \
    X(S_T3_M4, "Hehehe... talvez. Fica esperto com os dois lados!", "Hehehe... maybe. Stay sharp on both sides!")

typedef enum fnwf_str {
#define FNWF_STR_ENUM(id, pt, en) id,
    FNWF_STRINGS(FNWF_STR_ENUM)
#undef FNWF_STR_ENUM
        S_COUNT
} fnwf_str;

void fnwf_set_lang(fnwf_lang lang);
fnwf_lang fnwf_get_lang(void);
const char *T(fnwf_str id);

#endif
