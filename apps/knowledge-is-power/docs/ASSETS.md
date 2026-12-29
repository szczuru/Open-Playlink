# Lista assetów: input/app.apk

Same metadane. Pliki binarne zostają w `extracted/` i nie są kopiowane do portu.

- Ścieżki są względem katalogu głównego APK (i `extracted/`).
- „Rozmiar” to rozmiar pliku w bajtach; przy audio jest to kontener + plik `.resource`.
- Kolumna „Potrzebny” to ocena na podstawie nazw i użycia w kodzie, a nie wynik testu działającej aplikacji.

## 1. Pliki samodzielne

| Ścieżka w APK | Format | Rozmiar | Rola | Potrzebny |
|---|---|---:|---|---|
| `assets/sp_human_face_68_for_mobile.dat` | model dlib shape predictor (68 pkt) | 25 034 631 | punkty twarzy; ładowany przez `HybridFaceDetectionPluginNativeInterface::setup` | tak, dla efektów AR |
| `assets/FaceDetectionData/Cascades/Export_dat_2017-09-07_12-43_(-10_to_10_at_00_-10_-20_10_20)_cascade_15000and20.xml` | XML kaskady | 121 976 | starszy detektor twarzy | prawdopodobnie nie |
| `assets/FaceDetectionData/Cascades/Export_dat_2017-09-08_12-47_(-90_to_-15_at_00_-10_10)_cascade_5000and20_Left.xml` | XML kaskady | 106 261 | starszy detektor twarzy | prawdopodobnie nie |
| `assets/FaceDetectionData/Cascades/Export_dat_2017-09-08_12-55_(15_to_90_at_00_-10_10)_cascade_5000and20_Right.xml` | XML kaskady | 104 142 | starszy detektor twarzy | prawdopodobnie nie |
| `assets/FaceDetectionData/Landmarks/Export_training_Front.dat` | model punktów twarzy | 4 689 850 | starszy detektor twarzy | prawdopodobnie nie |
| `assets/FaceDetectionData/Landmarks/Export_training_Left.dat` | model punktów twarzy | 4 690 006 | starszy detektor twarzy | prawdopodobnie nie |
| `assets/FaceDetectionData/Landmarks/Export_training_Right.dat` | model punktów twarzy | 4 689 905 | starszy detektor twarzy | prawdopodobnie nie |
| `assets/FaceDetectionData/Landmarks/Landmark_Export_Real_Names.txt` | TXT | 360 | starszy detektor twarzy | prawdopodobnie nie |
| `assets/bin/Data/Managed/Metadata/global-metadata.dat` | metadane IL2CPP v24 | 6 433 136 | nazwy klas i literały | tylko do analizy |
| `assets/bin/Data/globalgamemanagers` | Unity SerializedFile v17 | 210 564 | indeks Resources i ustawienia | tylko do analizy |
| `assets/bin/Data/globalgamemanagers.assets` | Unity SerializedFile v17 | 437 004 | odwołania do skryptów | tylko do analizy |
| `assets/bin/Data/level0` | scena Unity | 73 576 | App-Loading | układ do odtworzenia |
| `assets/bin/Data/level1.split*` | scena Unity (.split0-3) | 3 288 640 | App-Master: cały interfejs | układ do odtworzenia |
| `assets/bin/Data/sharedassets0.assets.split*` | Unity SerializedFile (.split0-1) | 1 238 441 | assety App-Loading | tak |
| `assets/bin/Data/sharedassets1.assets.split*` | Unity SerializedFile (.split0-68) | 72 094 012 | assety App-Master | tak |
| `res/drawable/unity_static_splash.png` | PNG | 75 | ekran startowy | tak |
| `res/drawable-hdpi-v4/app_icon.png` | PNG | 9 931 | ikona | tak |
| `res/drawable-ldpi-v4/app_icon.png` | PNG | 3 214 | ikona | tak |
| `res/drawable-mdpi-v4/app_icon.png` | PNG | 5 051 | ikona | tak |
| `res/drawable-xhdpi-v4/app_banner.png` | PNG | 8 950 | baner TV | tak |
| `res/drawable-xhdpi-v4/app_icon.png` | PNG | 15 692 | ikona | tak |
| `res/drawable-xxhdpi-v4/app_icon.png` | PNG | 30 811 | ikona | tak |
| `res/drawable-xxxhdpi-v4/app_icon.png` | PNG | 50 319 | ikona | tak |
| `res/xml/file_provider_paths.xml` | binarny XML | 280 | ścieżki FileProvider | tak |

## 2. Zasoby Unity `Resources`

Nazwę logiczną odczytano z `ResourceManager` w `globalgamemanagers`. Pliki leżą w `assets/bin/Data/`.

| Nazwa w Resources | Plik w `assets/bin/Data/` | Format | Rozmiar | Rola | Potrzebny |
|---|---|---|---:|---|---|
| `animations/avatarselection` | `05b656fbdb32b0a4b853a05300a590e8` | AnimationClip  | 21 504 | animacja interfejsu | tak |
| `animations/cardflick_card` | `f3f2ec75b858ece42af69b74d3bc1441` | AnimationClip  | 6 928 | animacja interfejsu | tak |
| `animations/cardflick_hand_left` | `a96a1ba177bf4c5498e4f459822dfa6a` | AnimationClip  | 11 520 | animacja interfejsu | tak |
| `animations/cardflick_hand_up` | `198efe36810f0e5429e971c343712db5` | AnimationClip  | 9 360 | animacja interfejsu | tak |
| `audio/sounddata` | `31b90c5e23bc89f4e954d932e69f07fc` | TextAsset 18493 B | 22 612 | mapa eSoundEvent -> plik (JSON) | tak |
| `audio/sounds/challenge_guesstimate/guesstimate_confirm_answer` | `82da6a570db7a6f4e915fa07e009b930` + `.resource` | AudioClip 1ch 48000Hz 2.0s Vorbis | 20 676 | dźwięki wyzwań (łączenie, sortowanie, szacowanie) | tak |
| `audio/sounds/challenge_guesstimate/guesstimate_move_slider` | `3ed66b49902bead4fbada148eca48702` + `.resource` | AudioClip 1ch 48000Hz 0.1s Vorbis | 5 152 | dźwięki wyzwań (łączenie, sortowanie, szacowanie) | tak |
| `audio/sounds/challenge_phase/ui_challenge_answer_correct` | `f5313340b13526d4896b9b32f1845e6b` + `.resource` | AudioClip 1ch 48000Hz 1.6s Vorbis | 22 276 | dźwięki wyzwań (łączenie, sortowanie, szacowanie) | tak |
| `audio/sounds/challenge_phase/ui_challenge_answer_wrong` | `753392cb5f94680499468dda6c868836` + `.resource` | AudioClip 1ch 48000Hz 1.9s Vorbis | 16 836 | dźwięki wyzwań (łączenie, sortowanie, szacowanie) | tak |
| `audio/sounds/challenge_phase/ui_challenge_select_item/ui_challenge_select_item_01` | `a880b5ba25ea7c444bcf6438fcaf9770` + `.resource` | AudioClip 1ch 48000Hz 0.2s Vorbis | 7 172 | dźwięki wyzwań (łączenie, sortowanie, szacowanie) | tak |
| `audio/sounds/challenge_phase/ui_challenge_select_item/ui_challenge_select_item_02` | `18e1b96b4caddf04fa6cf6e42b3bd0f4` + `.resource` | AudioClip 1ch 48000Hz 0.3s Vorbis | 7 748 | dźwięki wyzwań (łączenie, sortowanie, szacowanie) | tak |
| `audio/sounds/challenge_phase/ui_challenge_select_item/ui_challenge_select_item_03` | `c2ba901ec36fe154cb6527e1bf9e74cd` + `.resource` | AudioClip 1ch 48000Hz 0.3s Vorbis | 7 716 | dźwięki wyzwań (łączenie, sortowanie, szacowanie) | tak |
| `audio/sounds/challenge_phase/ui_challenge_select_item/ui_challenge_select_item_04` | `b4b4809bfb37929439e52bdf878806ab` + `.resource` | AudioClip 1ch 48000Hz 0.4s Vorbis | 7 364 | dźwięki wyzwań (łączenie, sortowanie, szacowanie) | tak |
| `audio/sounds/debug/blank_sound` | `7f9098f633a19534d9fc8591b0c67f45` + `.resource` | AudioClip 1ch 48000Hz 1.8s Vorbis | 17 140 | test dźwięku | nie |
| `audio/sounds/frontend/ui_frontend_kip_logo_appear` | `5733d7123dc35d8419431f2c45a78c55` + `.resource` | AudioClip 1ch 48000Hz 3.3s Vorbis | 35 812 | dźwięki interfejsu | tak |
| `audio/sounds/frontend/ui_frontend_menu_swiped` | `c844b14096968e6468ce41f7774b4e38` + `.resource` | AudioClip 1ch 48000Hz 1.7s Vorbis | 23 552 | dźwięki interfejsu | tak |
| `audio/sounds/frontend/ui_frontend_passplay_click` | `2cd583ca8061eab40b850e136cb31638` + `.resource` | AudioClip 1ch 48000Hz 2.0s Vorbis | 27 460 | dźwięki interfejsu | tak |
| `audio/sounds/frontend/ui_frontend_start_button_appear` | `8f394484deda1ef4f9ee483327853fe7` + `.resource` | AudioClip 1ch 48000Hz 3.8s Vorbis | 43 240 | dźwięki interfejsu | tak |
| `audio/sounds/frontend/ui_frontend_start_button_click` | `7d54cc31effd0454381a66fc08e4701a` + `.resource` | AudioClip 1ch 48000Hz 2.3s Vorbis | 30 536 | dźwięki interfejsu | tak |
| `audio/sounds/frontend/ui_frontend_transition_to_game` | `f25196eb3fb226f4fa77d55629d6ffdb` + `.resource` | AudioClip 1ch 48000Hz 1.7s Vorbis | 21 352 | dźwięki interfejsu | tak |
| `audio/sounds/iwyk/intro_sequence/iwyk_openingsequence_monkeyhands_playontheps4_popup` | `7e430f1366af0304e8de498060001801` + `.resource` | AudioClip 1ch 48000Hz 0.6s Vorbis | 12 508 | dźwięki interfejsu | tak |
| `audio/sounds/iwyk/passandplay/iwyk_passandplay_bigreveal_musicbuild_0.16secsafter5onscreen` | `cc049d52c07b8e249b7a16095b1bf5ba` + `.resource` | AudioClip 1ch 48000Hz 6.7s Vorbis | 86 372 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_answer_time_reveal` | `8b29a7b1726a638408d75c8c589d2931` + `.resource` | AudioClip 1ch 48000Hz 3.0s Vorbis | 35 752 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_character_select` | `e0fb2f1000cfc8a4999cfd054bd6d753` + `.resource` | AudioClip 1ch 48000Hz 1.6s Vorbis | 17 252 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_powerplay_screen_transition_off` | `5d2d0516ad4dfab45917fce09f997dd1` + `.resource` | AudioClip 1ch 48000Hz 0.8s Vorbis | 12 180 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_pre_question_whoosh` | `eaa41c1a4c5c63b448c744d0d6314a24` + `.resource` | AudioClip 1ch 48000Hz 2.1s Vorbis | 25 544 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_question_timer_alert` | `9689c7bd2420bb440baed9c18ddd1c64` + `.resource` | AudioClip 1ch 48000Hz 0.9s Vorbis | 12 392 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_question_timer_finished` | `604854851f2e465408e81ae8d85290fc` + `.resource` | AudioClip 1ch 48000Hz 5.3s Vorbis | 58 508 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_question_timer_start` | `ed5a942506cf8014da280fc45b543874` + `.resource` | AudioClip 1ch 48000Hz 1.8s Vorbis | 26 408 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_question_timer_tick` | `edaab148252c12f43ac853a296ef4f4d` + `.resource` | AudioClip 1ch 48000Hz 0.2s Vorbis | 7 432 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_results_countdown_drumroll` | `2d047fa084b916048a5c7a7820d3e239` + `.resource` | AudioClip 1ch 48000Hz 8.7s Vorbis | 98 832 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_results_team1_point1` | `d8d4a1593ff0342468b5322078c37e26` + `.resource` | AudioClip 1ch 48000Hz 3.7s Vorbis | 42 984 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_results_team1_point2` | `4b3b865093048d64e95528355f3e014c` + `.resource` | AudioClip 1ch 48000Hz 3.9s Vorbis | 45 448 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_results_team1_point3` | `3705c2ab3c307ad4a91b1544779c1abd` + `.resource` | AudioClip 1ch 48000Hz 3.7s Vorbis | 42 728 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_results_team1_point4` | `c49ba65b06ce36f46a6ed0e58af41a39` + `.resource` | AudioClip 1ch 48000Hz 3.7s Vorbis | 42 344 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_results_team1_point5` | `e9565cb28a5a50c459d7c195e5764f5f` + `.resource` | AudioClip 1ch 48000Hz 3.6s Vorbis | 41 704 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_results_team2_point1` | `40d75afcb9af17e4b96e27e63920f4a4` + `.resource` | AudioClip 1ch 48000Hz 5.1s Vorbis | 56 584 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_results_team2_point2` | `e0438271ad0bd694392e56f18f926445` + `.resource` | AudioClip 1ch 48000Hz 4.4s Vorbis | 49 960 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_results_team2_point3` | `96dc7c26c063924408a108ec9061c04d` + `.resource` | AudioClip 1ch 48000Hz 4.4s Vorbis | 50 696 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_results_team2_point4` | `17e4307f26db11941862f50f897b0641` + `.resource` | AudioClip 1ch 48000Hz 4.3s Vorbis | 49 768 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_results_team2_point5` | `feb7e9f34a28e3641b68b8cbfbfb4149` + `.resource` | AudioClip 1ch 48000Hz 4.1s Vorbis | 47 400 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_results_winner` | `362de34e990e1f244b453cb38fdcc467` + `.resource` | AudioClip 1ch 48000Hz 8.9s Vorbis | 93 828 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_transition_pass_to_other_team` | `fe7bb10bb18f8714ebcafbcfd476f27e` + `.resource` | AudioClip 1ch 48000Hz 2.9s Vorbis | 35 700 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_transition_to_character_select` | `5d47bda0e33488740a4ebb0de51efe2a` + `.resource` | AudioClip 1ch 48000Hz 2.9s Vorbis | 34 708 | dźwięki Pass & Play | tak |
| `audio/sounds/passplay/ui_passplay_transition_to_ready` | `a961162f347643a42bde02722874a6d7` + `.resource` | AudioClip 1ch 48000Hz 1.1s Vorbis | 14 856 | dźwięki Pass & Play | tak |
| `audio/sounds/powerplay_bomb/powerplay_bomb_click` | `b3e49004454ec8c4c8ce2e3ed3fe39ad` + `.resource` | AudioClip 1ch 48000Hz 6.9s Vorbis | 70 876 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_freeze/powerplay_freeze_tap/powerplay_freeze_tap_01` | `2992f7da9d69ae7408514c77443e9032` + `.resource` | AudioClip 1ch 48000Hz 1.6s Vorbis | 24 320 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_freeze/powerplay_freeze_tap/powerplay_freeze_tap_02` | `b29457ce7f8a4a2438b26c721d55d581` + `.resource` | AudioClip 1ch 48000Hz 1.3s Vorbis | 19 328 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_freeze/powerplay_freeze_tap/powerplay_freeze_tap_03` | `eb16066afba7e1142ac3f620b88a3a23` + `.resource` | AudioClip 1ch 48000Hz 1.1s Vorbis | 18 368 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_freeze/powerplay_freeze_tap/powerplay_freeze_tap_04` | `76f3c859356641b449373d3752ff95e3` + `.resource` | AudioClip 1ch 48000Hz 1.1s Vorbis | 20 320 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_freeze/powerplay_freeze_tap/powerplay_freeze_tap_05` | `df3af8f6c701de442a41592b4f594845` + `.resource` | AudioClip 1ch 48000Hz 1.1s Vorbis | 18 560 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_freeze/powerplay_freeze_tap/powerplay_freeze_tap_06` | `0b0e9f5bba3db214bbe5044bdfe7e7a9` + `.resource` | AudioClip 1ch 48000Hz 1.6s Vorbis | 23 264 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_paint/powerplay_paint_wipe/powerplay_paint_wipe_01` | `1adadfc2ac9f5104c9ff00dae882b92c` + `.resource` | AudioClip 1ch 48000Hz 0.2s Vorbis | 6 656 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_paint/powerplay_paint_wipe/powerplay_paint_wipe_02` | `8acbee3e8d452ea4d9556b57df121d91` + `.resource` | AudioClip 1ch 48000Hz 0.2s Vorbis | 6 784 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_paint/powerplay_paint_wipe/powerplay_paint_wipe_03` | `96756ceb2cc6c0b46bb1ab4bd2790a20` + `.resource` | AudioClip 1ch 48000Hz 0.2s Vorbis | 6 816 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_paint/powerplay_paint_wipe/powerplay_paint_wipe_04` | `4fe4fc007da64d34c9d767da120119dd` + `.resource` | AudioClip 1ch 48000Hz 0.2s Vorbis | 6 944 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_paint/powerplay_paint_wipe/powerplay_paint_wipe_05` | `c7e26ae4c06c435468d6e39c0d603a28` + `.resource` | AudioClip 1ch 48000Hz 0.2s Vorbis | 6 528 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_paint/powerplay_paint_wipe/powerplay_paint_wipe_06` | `6dddeee18569456479dedd7098f4215f` + `.resource` | AudioClip 1ch 48000Hz 0.3s Vorbis | 7 648 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_paint/powerplay_paint_wipe/powerplay_paint_wipe_07` | `5773ef0bd403c3047b7c9f1162e8aefb` + `.resource` | AudioClip 1ch 48000Hz 0.2s Vorbis | 6 688 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_paint/powerplay_paint_wipe/powerplay_paint_wipe_08` | `e58eb95b4c8906a4b93950941eb4c6e2` + `.resource` | AudioClip 1ch 48000Hz 0.3s Vorbis | 7 456 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_paint/powerplay_paint_wipe/powerplay_paint_wipe_09` | `f1530de3c32b1ae449a2f0d2cd61871c` + `.resource` | AudioClip 1ch 48000Hz 0.4s Vorbis | 8 576 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_paint/powerplay_paint_wipe/powerplay_paint_wipe_10` | `6e169a3886ef2c549a904d657ed0c913` + `.resource` | AudioClip 1ch 48000Hz 0.6s Vorbis | 10 464 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_paint/powerplay_paint_wipe/powerplay_paint_wipe_11` | `98f35b1914e7cee46bcde08706feb35c` + `.resource` | AudioClip 1ch 48000Hz 0.4s Vorbis | 8 032 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_paint/powerplay_paint_wipe/powerplay_paint_wipe_12` | `ec638d757bf4ee54f9703ba57d378899` + `.resource` | AudioClip 1ch 48000Hz 0.3s Vorbis | 7 008 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_paint/powerplay_paint_wipe/powerplay_paint_wipe_13` | `c58e5976b2323c64b881cb0503f3c132` + `.resource` | AudioClip 1ch 48000Hz 0.5s Vorbis | 9 408 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_paint/powerplay_paint_wipe/powerplay_paint_wipe_14` | `b73b3cd14ad31384691dd7277fe30be4` + `.resource` | AudioClip 1ch 48000Hz 0.3s Vorbis | 7 040 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_paint/powerplay_paint_wipe/powerplay_paint_wipe_15` | `ee2c92050d0be3849bc81ecb01b14cbd` + `.resource` | AudioClip 1ch 48000Hz 0.3s Vorbis | 6 976 | dźwięki Power Play | tak |
| `audio/sounds/powerplay_paint/powerplay_paint_wipe/powerplay_paint_wipe_16` | `5ac041d06ccf8db4d90b59b3a7cd5726` + `.resource` | AudioClip 1ch 48000Hz 0.4s Vorbis | 8 288 | dźwięki Power Play | tak |
| `audio/sounds/profile_phase/ui_profile_camera_view_appear` | `5c6cabc728b583840b3ea52369fcf80a` + `.resource` | AudioClip 1ch 48000Hz 1.1s Vorbis | 15 176 | dźwięki tworzenia profilu | tak |
| `audio/sounds/profile_phase/ui_profile_character_reserved` | `b9ff3daf1043caf43bc9cca5bab03fae` + `.resource` | AudioClip 1ch 48000Hz 1.1s Vorbis | 14 408 | dźwięki tworzenia profilu | tak |
| `audio/sounds/profile_phase/ui_profile_character_select_click` | `e463f854673d5e34ba5c185c12777e54` + `.resource` | AudioClip 1ch 48000Hz 2.8s Vorbis | 33 036 | dźwięki tworzenia profilu | tak |
| `audio/sounds/profile_phase/ui_profile_confirm_this_is_you` | `6541a5f140cb28647832080cba8e6c47` + `.resource` | AudioClip 1ch 48000Hz 3.5s Vorbis | 44 552 | dźwięki tworzenia profilu | tak |
| `audio/sounds/profile_phase/ui_profile_is_this_you` | `d35ff42f951b129428c75adc29af6808` + `.resource` | AudioClip 1ch 48000Hz 2.5s Vorbis | 32 480 | dźwięki tworzenia profilu | tak |
| `audio/sounds/profile_phase/ui_profile_namebox_appear` | `682c01cdbeb05424b836da2349417b0e` + `.resource` | AudioClip 1ch 48000Hz 2.6s Vorbis | 29 156 | dźwięki tworzenia profilu | tak |
| `audio/sounds/profile_phase/ui_profile_namebox_click_off` | `84227211301853f478cf334d50ab4a76` + `.resource` | AudioClip 1ch 48000Hz 0.6s Vorbis | 10 340 | dźwięki tworzenia profilu | tak |
| `audio/sounds/profile_phase/ui_profile_namebox_click_on` | `3a86ae10eefbcf74782ec178172284b8` + `.resource` | AudioClip 1ch 48000Hz 0.7s Vorbis | 11 812 | dźwięki tworzenia profilu | tak |
| `audio/sounds/profile_phase/ui_profile_take_photo` | `18950c7371276984799a80532e1157f3` + `.resource` | AudioClip 1ch 48000Hz 1.6s Vorbis | 21 248 | dźwięki tworzenia profilu | tak |
| `audio/sounds/profile_phase/ui_profile_tick_click` | `9b96877777ef1de478791849b4eb4512` + `.resource` | AudioClip 1ch 48000Hz 1.3s Vorbis | 16 928 | dźwięki tworzenia profilu | tak |
| `audio/sounds/profile_phase/ui_profile_transition_to_character_select` | `4d8db71491997d944a753406fdebca95` + `.resource` | AudioClip 1ch 48000Hz 0.7s Vorbis | 11 572 | dźwięki tworzenia profilu | tak |
| `audio/sounds/profile_phase/ui_profile_transition_to_confirm_screen` | `6e56fee5c3ea3db4b8e46d6cbbbe7cf2` + `.resource` | AudioClip 1ch 48000Hz 2.1s Vorbis | 27 440 | dźwięki tworzenia profilu | tak |
| `audio/sounds/question_phase/ui_question_answer_is_wrong` | `4c2779b57805c9340ac5365aadab9850` + `.resource` | AudioClip 1ch 48000Hz 1.5s Vorbis | 15 716 | dźwięki pytań | tak |
| `audio/sounds/question_phase/ui_question_category_select_appear` | `00b3003cd73a12d4f9f274baab14672f` + `.resource` | AudioClip 1ch 48000Hz 0.6s Vorbis | 10 252 | dźwięki pytań | tak |
| `audio/sounds/question_phase/ui_question_category_select_click` | `07e6e8fa4b4ec1948be68002da3991b5` + `.resource` | AudioClip 1ch 48000Hz 0.9s Vorbis | 15 884 | dźwięki pytań | tak |
| `audio/sounds/question_phase/ui_question_choose_answer` | `4fe6266584be87a47ae617c1ae835a81` + `.resource` | AudioClip 1ch 48000Hz 3.6s Vorbis | 45 028 | dźwięki pytań | tak |
| `audio/sounds/question_phase/ui_question_powerpick_appear` | `f495cd58114a35644bc84bf8398a0b33` + `.resource` | AudioClip 1ch 48000Hz 0.5s Vorbis | 9 860 | dźwięki pytań | tak |
| `audio/sounds/question_phase/ui_question_powerpick_click` | `d1aa034ba37f8934b827ad41449a68a2` + `.resource` | AudioClip 1ch 48000Hz 1.7s Vorbis | 21 028 | dźwięki pytań | tak |
| `audio/sounds/question_phase/ui_question_powerpick_disappear` | `d7c905fd430924c47a354b639d6366b1` + `.resource` | AudioClip 1ch 48000Hz 1.2s Vorbis | 15 496 | dźwięki pytań | tak |
| `audio/sounds/question_phase/ui_question_powerplay_scramble_appear` | `c52ccc0b15616474796eb64874ab7ec2` + `.resource` | AudioClip 1ch 48000Hz 0.2s Vorbis | 7 024 | dźwięki pytań | tak |
| `audio/sounds/question_phase/ui_question_powerplay_scramble_finished` | `e8354ae094bd29244846e7e8b55f0349` + `.resource` | AudioClip 1ch 48000Hz 2.9s Vorbis | 35 216 | dźwięki pytań | tak |
| `audio/sounds/question_phase/ui_question_powerplay_scramble_loop` | `8c4826970a7417f4daa689aeef3b6252` + `.resource` | AudioClip 1ch 48000Hz 1.5s Vorbis | 36 556 | dźwięki pytań | tak |
| `audio/sounds/question_phase/ui_question_powerplay_select` | `fce92245073616a49b52d8b42cce0a79` + `.resource` | AudioClip 1ch 48000Hz 0.8s Vorbis | 11 876 | dźwięki pytań | tak |
| `audio/sounds/question_phase/ui_question_powerplay_target_select_on` | `37537ad700683d84f865b33ea0b49739` + `.resource` | AudioClip 1ch 48000Hz 1.0s Vorbis | 14 768 | dźwięki pytań | tak |
| `audio/sounds/question_phase/ui_question_powerplay_target_select_release` | `37126caa88731c94389a88330d554eac` + `.resource` | AudioClip 1ch 48000Hz 3.0s Vorbis | 36 404 | dźwięki pytań | tak |
| `audio/sounds/test_0` | `720bc59baaba471418eecc95d63d6ffc` + `.resource` | AudioClip 1ch 48000Hz 0.2s Vorbis | 6 640 | test dźwięku | nie |
| `audio/sounds/test_1` | `1adfe406dcd35e74f93041c2b2a8d01f` + `.resource` | AudioClip 1ch 48000Hz 0.2s Vorbis | 5 808 | test dźwięku | nie |
| `audio/sounds/test_2` | `cdbc9a21aa142454090be91359cca8bc` + `.resource` | AudioClip 1ch 48000Hz 0.2s Vorbis | 6 640 | test dźwięku | nie |
| `audio/sounds/ui_click_general` | `628fc50e0bc91744b8274a32a1767045` + `.resource` | AudioClip 1ch 48000Hz 1.3s Vorbis | 16 920 | dźwięki interfejsu | tak |
| `audio/sounds/ui_continue_button_appear` | `7abc853f1bb1f9244a714ab1bf4d150c` + `.resource` | AudioClip 1ch 48000Hz 1.7s Vorbis | 21 220 | dźwięki interfejsu | tak |
| `audio/sounds/ui_game_start_complete` | `9a44b7174e45711438abe6ec56537663` + `.resource` | AudioClip 1ch 48000Hz 4.0s Vorbis | 44 128 | dźwięki interfejsu | tak |
| `audio/sounds/ui_game_start_hold` | `d1589fbd653d1cc4589ca838fc546028` + `.resource` | AudioClip 1ch 48000Hz 2.0s Vorbis | 28 924 | dźwięki interfejsu | tak |
| `audio/sounds/ui_general/ui_settings_menu_back` | `7fd128a786fbd61438d2ba89bba06766` + `.resource` | AudioClip 2ch 48000Hz 0.2s Vorbis | 10 432 | dźwięki interfejsu | tak |
| `audio/sounds/ui_general/ui_settings_menu_close` | `d467ababc4af00342bb30e7d99947c80` + `.resource` | AudioClip 2ch 48000Hz 0.7s Vorbis | 48 512 | dźwięki interfejsu | tak |
| `audio/sounds/ui_general/ui_settings_menu_open` | `c4652924a7c133e479c80b7d71db66ba` + `.resource` | AudioClip 2ch 48000Hz 2.2s Vorbis | 99 136 | dźwięki interfejsu | tak |
| `audio/sounds/ui_general/ui_settngs_menu_select` | `4470c040cbb3f674dbf1772e3fe0393f` + `.resource` | AudioClip 2ch 48000Hz 0.1s Vorbis | 11 200 | dźwięki interfejsu | tak |
| `audio/sounds/ui_powerplay_menu_unfold/ui_powerplay_menu_unfold_01` | `fdaa1b7819d368f439147c827ce4c544` + `.resource` | AudioClip 1ch 48000Hz 1.7s Vorbis | 17 956 | dźwięki Power Play | tak |
| `audio/sounds/ui_powerplay_menu_unfold/ui_powerplay_menu_unfold_02` | `02f4eb7abf82f8a49963f444b98bc089` + `.resource` | AudioClip 1ch 48000Hz 1.7s Vorbis | 18 052 | dźwięki Power Play | tak |
| `audio/sounds/ui_scroll_of_knowledge_click` | `5c8bc05de8de56e419cb3b3548850258` + `.resource` | AudioClip 1ch 48000Hz 7.0s Vorbis | 78 244 | dźwięki interfejsu | tak |
| `audio/sounds/ui_select` | `8210a2d93cf8ceb4394827049b307e7c` + `.resource` | AudioClip 1ch 48000Hz 0.2s Vorbis | 6 644 | dźwięki interfejsu | tak |
| `backgrounds/prototypebg` | `b743e7a35ab989843baad10fb89f6fad` | Texture2D 16x16 ETC_RGB4 | 4 328 | obraz testowy / prototyp | nie |
| `benchmark_image_large` | `4eddcc316c98db64abfc30652c4f1dd6` | Texture2D 600x600 RGB24 | 1 084 212 | przykład wtyczki dlib | nie |
| `benchmark_image_small` | `d650bf66dd6f3e444a14dfe95ab29b09` | Texture2D 300x300 RGB24 | 274 212 | przykład wtyczki dlib | nie |
| `bitmapfont/smallfont/smallfont` | `80b9894a75c25bb49be12f3bf3657785` | Material  | 4 200 | czcionka bitmapowa | opcjonalnie |
| `bitmapfont/smallfont/smallfont` | `dda5838cd2924fe4d9bd3db2d5078915` | GameObject  | 8 208 | czcionka bitmapowa | opcjonalnie |
| `bitmapfont/smallfont/smallfont` | `2c21a57d0a99fac43965e0e8a140fd86` | TextAsset 11240 B | 15 356 | czcionka bitmapowa | opcjonalnie |
| `bitmapfont/smallfont/smallfont_0` | `43df7e980e66d1f4cbf5b99a1c3accea` | Texture2D 128x128 RGBA32 | 69 736 | czcionka bitmapowa | opcjonalnie |
| `buttonprofiles/buttonprofiles` | `04cc15dc5ad8ea34c9168fad3c9abbad` | TextAsset 218900 B | 223 020 | profile animacji przycisków (JSON) | tak |
| `cat` | `02f4f480b973f9748904cc7123edba99` | Texture2D 640x425 RGB24 | 820 192 | przykład wtyczki dlib | nie |
| `controlledimages/avatars/avatarglitteroutline_cowgirl` | `680068e7989bf2a419359f24249bba31` | Texture2D 256x512 ETC2_RGBA8 | 135 288 | awatar, brokatowa ramka | tak |
| `controlledimages/avatars/avatarglitteroutline_hotdog` | `1a80becfccbd8db43b38112ce23fb170` | Texture2D 256x512 ETC2_RGBA8 | 135 288 | awatar, brokatowa ramka | tak |
| `controlledimages/avatars/avatarglitteroutline_mountaineer` | `8fcaf1f601b852642888d6d960383f47` | Texture2D 256x512 ETC2_RGBA8 | 135 292 | awatar, brokatowa ramka | tak |
| `controlledimages/avatars/avatarglitteroutline_princess` | `966bcd3d02a55fe48a42174a1960619a` | Texture2D 256x512 ETC2_RGBA8 | 135 292 | awatar, brokatowa ramka | tak |
| `controlledimages/avatars/avatarglitteroutline_scientist` | `b605d5157a9d91446b1e96212a38e0b2` | Texture2D 256x512 ETC2_RGBA8 | 135 292 | awatar, brokatowa ramka | tak |
| `controlledimages/avatars/avatarglitteroutline_skulllady` | `bb8a227758b4b6a49be90f67266fe10f` | Texture2D 256x512 ETC2_RGBA8 | 135 292 | awatar, brokatowa ramka | tak |
| `controlledimages/avatars/avatarglitteroutline_spaceman` | `3c00252a9a8c7e844aa13cbb61b3d2b7` | Texture2D 256x512 ETC2_RGBA8 | 135 292 | awatar, brokatowa ramka | tak |
| `controlledimages/avatars/avatarglitteroutline_wizard` | `a3bfd8df00feb2145b07be19885e9092` | Texture2D 256x512 ETC2_RGBA8 | 135 288 | awatar, brokatowa ramka | tak |
| `controlledimages/avatars/avatarnooutline_cowgirl` | `b4af359bbe0baab4eae17e1e972c0cbc` | Texture2D 256x512 ETC2_RGBA8 | 135 284 | awatar bez obrysu | tak |
| `controlledimages/avatars/avatarnooutline_hotdog` | `2ea51f04eed8088478ae3d599dcff644` | Texture2D 256x512 ETC2_RGBA8 | 135 284 | awatar bez obrysu | tak |
| `controlledimages/avatars/avatarnooutline_mountaineer` | `77b0b2fde004e4d45bc71e1ca0acdb29` | Texture2D 256x512 ETC2_RGBA8 | 135 288 | awatar bez obrysu | tak |
| `controlledimages/avatars/avatarnooutline_princess` | `cf5a8c25597014b4cb6a5a17022716f4` | Texture2D 256x512 ETC2_RGBA8 | 135 284 | awatar bez obrysu | tak |
| `controlledimages/avatars/avatarnooutline_scientist` | `7d82a3516a7e437459552ebe00cad790` | Texture2D 256x512 ETC2_RGBA8 | 135 288 | awatar bez obrysu | tak |
| `controlledimages/avatars/avatarnooutline_skulllady` | `9ab63ed7acf80f048a6778ad3d2bbebd` | Texture2D 256x512 ETC2_RGBA8 | 135 288 | awatar bez obrysu | tak |
| `controlledimages/avatars/avatarnooutline_spaceman` | `20684cf86e43be548941ebd91c0c6d43` | Texture2D 256x512 ETC2_RGBA8 | 135 284 | awatar bez obrysu | tak |
| `controlledimages/avatars/avatarnooutline_wizard` | `993c289c46d1ce54682654f6ee44775e` | Texture2D 256x512 ETC2_RGBA8 | 135 284 | awatar bez obrysu | tak |
| `controlledimages/avatars/avatarwithoutline_cowgirl` | `1092a72db75334e41ab54be100da5c8d` | Texture2D 256x512 ETC2_RGBA8 | 135 288 | awatar z obrysem | tak |
| `controlledimages/avatars/avatarwithoutline_hotdog` | `af9bc608135c5b946b22d31d2ecb734a` | Texture2D 256x512 ETC2_RGBA8 | 135 284 | awatar z obrysem | tak |
| `controlledimages/avatars/avatarwithoutline_mountaineer` | `f49a5ba37dd81ed43b75cd86d2be399b` | Texture2D 256x512 ETC2_RGBA8 | 135 292 | awatar z obrysem | tak |
| `controlledimages/avatars/avatarwithoutline_princess` | `433491a8452c3f145a59981b272c65bd` | Texture2D 256x512 ETC2_RGBA8 | 135 288 | awatar z obrysem | tak |
| `controlledimages/avatars/avatarwithoutline_scientist` | `50cc3497effb0e74ea1b99ce485fac7c` | Texture2D 256x512 ETC2_RGBA8 | 135 288 | awatar z obrysem | tak |
| `controlledimages/avatars/avatarwithoutline_skulllady` | `b5f110e52fb732a44a072385ec5b5d20` | Texture2D 256x512 ETC2_RGBA8 | 135 288 | awatar z obrysem | tak |
| `controlledimages/avatars/avatarwithoutline_spaceman` | `fd293c74b6238f34e92c905f23f33ceb` | Texture2D 256x512 ETC2_RGBA8 | 135 288 | awatar z obrysem | tak |
| `controlledimages/avatars/avatarwithoutline_wizard` | `94ebf8538db93a7489b5097592eecbdc` | Texture2D 256x512 ETC2_RGBA8 | 135 284 | awatar z obrysem | tak |
| `controlledimages/avatars/loseravatar_cowgirl` | `38615da2a8af2dc41894156b8cf8e363` | Texture2D 256x512 ETC2_RGBA8 | 179 008 | awatar przegranego | tak |
| `controlledimages/avatars/loseravatar_hotdog` | `d6ff82827b3933d46b735b051e62c57b` | Texture2D 256x512 ETC2_RGBA8 | 179 008 | awatar przegranego | tak |
| `controlledimages/avatars/loseravatar_mountaineer` | `a5360aba0ca1fe249adbd6201fe4bd6e` | Texture2D 256x512 ETC2_RGBA8 | 179 012 | awatar przegranego | tak |
| `controlledimages/avatars/loseravatar_princess` | `852597a99c5d9f547918c00a97ad8ac5` | Texture2D 256x512 ETC2_RGBA8 | 179 008 | awatar przegranego | tak |
| `controlledimages/avatars/loseravatar_scientist` | `1ffb8814a0a767242af8e277db6d8d67` | Texture2D 256x512 ETC2_RGBA8 | 179 012 | awatar przegranego | tak |
| `controlledimages/avatars/loseravatar_skulllady` | `cce20721108390b4c87e8bf598163dcc` | Texture2D 256x512 ETC2_RGBA8 | 179 012 | awatar przegranego | tak |
| `controlledimages/avatars/loseravatar_spaceman` | `24123c100ab84ff498fb19a1767fd67f` | Texture2D 256x512 ETC2_RGBA8 | 179 008 | awatar przegranego | tak |
| `controlledimages/avatars/loseravatar_wizard` | `30acc8dfd7eb30546a91839ca0869e98` | Texture2D 256x512 ETC2_RGBA8 | 179 008 | awatar przegranego | tak |
| `controlledimages/avatars/winneravatar_cowgirl` | `7a9dba3e86fcd7e4dad0f10db2898bb7` | Texture2D 256x512 ETC2_RGBA8 | 179 008 | awatar zwycięzcy | tak |
| `controlledimages/avatars/winneravatar_hotdog` | `a06b025ccf2dfa349aa8d4c5829eed75` | Texture2D 256x512 ETC2_RGBA8 | 179 008 | awatar zwycięzcy | tak |
| `controlledimages/avatars/winneravatar_mountaineer` | `9f803c320e77c1f4fb91ded6214d6944` | Texture2D 256x512 ETC2_RGBA8 | 179 012 | awatar zwycięzcy | tak |
| `controlledimages/avatars/winneravatar_princess` | `4e86d8a8418274f42b7794123ac8af51` | Texture2D 256x512 ETC2_RGBA8 | 179 012 | awatar zwycięzcy | tak |
| `controlledimages/avatars/winneravatar_scientist` | `3fd43f25d8875ca4e800c56cd2b86a01` | Texture2D 256x512 ETC2_RGBA8 | 179 012 | awatar zwycięzcy | tak |
| `controlledimages/avatars/winneravatar_skulllady` | `d54f1ae47e0c0ed4a86a1ff9d4431fd8` | Texture2D 256x512 ETC2_RGBA8 | 179 012 | awatar zwycięzcy | tak |
| `controlledimages/avatars/winneravatar_spaceman` | `98ec462c0a58369429033571a399840d` | Texture2D 256x512 ETC2_RGBA8 | 179 012 | awatar zwycięzcy | tak |
| `controlledimages/avatars/winneravatar_wizard` | `2e07e02606f1d5f47b52c951d9fe5042` | Texture2D 256x512 ETC2_RGBA8 | 179 008 | awatar zwycięzcy | tak |
| `controlledimages/doors/door_01` | `da8f89fe9a5d888439f5450a45af9d59` | Texture2D 256x512 ETC2_RGBA8 | 135 268 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_02` | `6f537b0b10e350c44b09e422f15a6833` | Texture2D 256x512 ETC2_RGBA8 | 135 268 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_03` | `3661da3b656a0d84f859d73652e83b06` | Texture2D 256x512 ETC2_RGBA8 | 135 268 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_04` | `77f199617b4a1ca49956b9ffc52d6653` | Texture2D 256x512 ETC2_RGBA8 | 135 268 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_05` | `8fcd498a2d1013b4fbaa31b521ef4cf2` | Texture2D 256x512 ETC2_RGBA8 | 135 268 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_06` | `45cadb1d0ce5ac24c9ebdbb73575192a` | Texture2D 256x512 ETC2_RGBA8 | 135 268 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_07` | `b817e8cdcce59a248a62420244ff40d1` | Texture2D 256x512 ETC2_RGBA8 | 135 268 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_08` | `64783dd85ee40b94da3628fac5bfc779` | Texture2D 256x512 ETC2_RGBA8 | 135 268 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_09` | `f127d88ed42c1514c87262cef53cfd86` | Texture2D 256x512 ETC2_RGBA8 | 135 268 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_10` | `244114c31f69f804fb92c3f8a09f5b55` | Texture2D 256x512 ETC2_RGBA8 | 135 268 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_glitter_01` | `2bf2b99455e3fab4c8356f7bac214122` | Texture2D 512x512 ETC2_RGBA8 | 266 348 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_glitter_02` | `469e7d8c88a2e6c478adc5d16e1f9034` | Texture2D 512x512 ETC2_RGBA8 | 266 348 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_glitter_03` | `c674113812026d74ca415350cc351aad` | Texture2D 512x512 ETC2_RGBA8 | 266 348 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_glitter_04` | `d4aa0ef3ea381844aadf7fc34948942d` | Texture2D 512x512 ETC2_RGBA8 | 266 348 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_glitter_05` | `dff0844abb2e0fd46b617d94cc3cb870` | Texture2D 512x512 ETC2_RGBA8 | 266 348 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_glitter_06` | `93c134d2ca45b4244a6a72620d57041f` | Texture2D 512x512 ETC2_RGBA8 | 266 348 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_glitter_07` | `bf7f60732764c744386dbd8992ac9b14` | Texture2D 512x512 ETC2_RGBA8 | 266 348 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_glitter_08` | `ae5a7ef2e65e6ed478269a8b2ffe9532` | Texture2D 512x512 ETC2_RGBA8 | 266 348 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_glitter_09` | `8bb2f77a37187754982f4432a8e4ca0e` | Texture2D 512x512 ETC2_RGBA8 | 266 348 | drzwi wyboru kategorii | tak |
| `controlledimages/doors/door_glitter_10` | `1c3d5c5bc3d888342af74cb24b0fbcb0` | Texture2D 512x512 ETC2_RGBA8 | 266 348 | drzwi wyboru kategorii | tak |
| `controlledimages/introslides/slide1_bg` | `28d03407db15eb943a734794e8b89e58` | Texture2D 1024x512 ETC_RGB4 | 266 344 | slajdy wprowadzające | tak |
| `controlledimages/introslides/slide1_gof` | `b00e39a65e00829409636dc8e6318c90` | Texture2D 1024x1024 ETC2_RGBA8 | 1 052 776 | slajdy wprowadzające | tak |
| `controlledimages/introslides/slide1_lov` | `0bb02e92339d6b94da6cdc4953558101` | Texture2D 512x1024 ETC2_RGBA8 | 528 488 | slajdy wprowadzające | tak |
| `controlledimages/introslides/slide1_sci` | `89785f1c6a687a54382ae92858ba1470` | Texture2D 1024x1024 ETC2_RGBA8 | 1 052 776 | slajdy wprowadzające | tak |
| `controlledimages/introslides/slide1_wiz` | `597d701fe0a62334db23a1931c9bf454` | Texture2D 1024x1024 ETC2_RGBA8 | 1 052 776 | slajdy wprowadzające | tak |
| `controlledimages/introslides/slide2_gof` | `19eb354c5f893b54c8bb7fb40ec9fc6b` | Texture2D 1024x1024 ETC2_RGBA8 | 1 052 776 | slajdy wprowadzające | tak |
| `controlledimages/introslides/slide2_lov` | `2e58e33740f956d428a5d41d4b5eca01` | Texture2D 512x1024 ETC2_RGBA8 | 528 488 | slajdy wprowadzające | tak |
| `controlledimages/introslides/slide2_sci` | `99255fc5f52b15049ad69c29d29d578f` | Texture2D 1024x1024 ETC2_RGBA8 | 1 052 776 | slajdy wprowadzające | tak |
| `controlledimages/introslides/slide2_table` | `e80742543d09f624dbff5c124149d72b` | Texture2D 1024x256 ETC2_RGBA8 | 266 344 | slajdy wprowadzające | tak |
| `controlledimages/introslides/slide2_wiz` | `4c28ce37af4245d4abdddd6d567702dc` | Texture2D 512x1024 ETC2_RGBA8 | 528 488 | slajdy wprowadzające | tak |
| `controlledimages/rainbow/rainbowbg` | `54862e227375a5f4aad7ffbdcee4c209` | Texture2D 16x2048 ETC2_RGBA8 | 36 968 | tęczowe tło finału | tak |
| `controlledimages/scroll/kip_scroll_1` | `2787d52def2a088418a09ca5029f74db` | Texture2D 512x256 ETC2_RGBA8 | 135 272 | zwój z ciekawostką | tak |
| `controlledimages/scroll/kip_scroll_2` | `6ff51f2a2ad59754f913cca32dcaf2de` | Texture2D 512x256 ETC2_RGBA8 | 135 272 | zwój z ciekawostką | tak |
| `controlledimages/scroll/kip_scroll_3` | `6e70e664ecd5c944aa022f77c7132a5f` | Texture2D 512x512 ETC2_RGBA8 | 266 344 | zwój z ciekawostką | tak |
| `controlledimages/scroll/kip_scroll_4` | `c90af0f69888411469c01d514c0819e0` | Texture2D 512x1024 ETC2_RGBA8 | 528 488 | zwój z ciekawostką | tak |
| `debugimages/questionmarkimage` | `e488cfc7d9f54b140b0fd2ebf1145ebe` | Texture2D 128x256 ETC_RGB4 | 20 592 | obraz testowy / prototyp | nie |
| `debugimages/spinner` | `089a796a3bc625a49b77710c5b72eeb0` | Texture2D 256x256 ETC2_RGBA8 | 91 604 | obraz testowy / prototyp | nie |
| `family` | `1a1104c708dd5324ea04ed6e0da67610` | Texture2D 1000x750 RGB24 | 2 254 196 | przykład wtyczki dlib | nie |
| `guesstimatevisualdata/questions/empty.guq` | `b7af3224c4dbfa743a1d1cccf90f69ba` | TextAsset 516 B | 4 632 | puste dane pytania | opcjonalnie |
| `guesstimatevisualdata/templates/centre_distance.gut` | `37240601f2f363841b0f1bea8cd08d43` | TextAsset 17301 B | 21 428 | szablon wizualny szacowania (JSON) | tak |
| `guesstimatevisualdata/templates/diagonal.gut` | `976eec5f6193681469671c19990b5efb` | TextAsset 12718 B | 16 836 | szablon wizualny szacowania (JSON) | tak |
| `guesstimatevisualdata/templates/empty.gut` | `d63b4246137f78744b4808658a2542ef` | TextAsset 513 B | 4 632 | szablon wizualny szacowania (JSON) | tak |
| `guesstimatevisualdata/templates/how_big.gut` | `554a7250ba2331e4ea7324b27feeb264` | TextAsset 8128 B | 12 244 | szablon wizualny szacowania (JSON) | tak |
| `guesstimatevisualdata/templates/how_big_anchor.gut` | `569dbc54b6da0a1449acaef60030c2fc` | TextAsset 12708 B | 16 832 | szablon wizualny szacowania (JSON) | tak |
| `guesstimatevisualdata/templates/left_to_right_extra_object.gut` | `9b5200135ea76bc48ae47f8c8665494f` | TextAsset 16541 B | 20 680 | szablon wizualny szacowania (JSON) | tak |
| `guesstimatevisualdata/templates/left_to_right_six_objects.gut` | `73aa3ee6b1f890844bbbf87c571be71d` | TextAsset 24161 B | 28 300 | szablon wizualny szacowania (JSON) | tak |
| `guesstimatevisualdata/templates/split_count.gut` | `4a678e4db2660c045a28f2202ddb9ef7` | TextAsset 11953 B | 16 076 | szablon wizualny szacowania (JSON) | tak |
| `guesstimatevisualdata/templates/width_counter.gut` | `a51b327e437629d479438d4626c9031e` | TextAsset 8135 B | 12 260 | szablon wizualny szacowania (JSON) | tak |
| `lena` | `fb92d644285e898498ad71e6b578582f` | Texture2D 512x512 RGB24 | 790 624 | przykład wtyczki dlib | nie |
| `loadingscreenimages/sonypresents_ar` | `403d25dd5044c2944a094427de958567` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_brapor` | `ab6f574c7472ff94dad56164d3fdb194` | Texture2D 1024x256 RGB24 | 790 640 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_cze` | `bc2532719b4a1e341a0ee2cbff865207` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_da` | `d994e106d40936f408b87988c07dd20f` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_deu` | `28d3ca5facf6ec746af276ba04a95aa8` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_el` | `67898ea89d30a4c45992a4d14c98ee93` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_esp` | `c064c8a83ced8174db450696e7bac4e4` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_fi` | `d32988a9421aaca4f9680055ccd90d25` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_fra` | `52511bfb6f2c3634f9ab4fd0335155fb` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_gbr` | `sharedassets0.assets.split*` | Texture2D 1024x256 RGB24 | 786 540 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_hun` | `34b3665312d4d4c44be9e1f4eea5437b` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_ita` | `1ce127ed5e1743141a04847d52052545` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_latesp` | `ff3d577bbce09374da6bab3a4557516b` | Texture2D 1024x256 RGB24 | 790 640 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_nl` | `722c44469ca8a8b40b44723e5a1d8079` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_no` | `4fccf3582fe8da04f9d01052cada5729` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_pol` | `0200d5674c91ddf4291a9694593164a0` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_prt` | `3884f3810082c8a4781932d0ff98e765` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_rus` | `559a7a5fd3c349647807664aa667b2fc` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_sv` | `f87fb0f3bb6ac7248a9ca7118f1feecc` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_tr` | `61547e08c8a2755468afcafc9cbb2961` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `loadingscreenimages/sonypresents_usa` | `9559c23cc2741884487b719f3af075dc` | Texture2D 1024x256 RGB24 | 790 636 | plansza „Sony presents” | opcjonalnie |
| `localisation/apptext_ar.loc` | `216399d2c83e6d4439d2c092e3ce86e0` | TextAsset 84947 B | 89 068 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_cs.loc` | `0874d0f23896dbc4ab9ae346c4556ac9` | TextAsset 67527 B | 71 648 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_da.loc` | `15fc7c9b0c14c4048bbed2370ce3fd05` | TextAsset 64661 B | 68 784 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_dbg_abc.loc` | `016cff4fbef0d654b8d8225b24757f8e` | TextAsset 109123 B | 113 248 | testowy zestaw tekstów | nie |
| `localisation/apptext_dbg_es.loc` | `9a8a7a8a7d7af0a4583a2d41dbc6883b` | TextAsset 21675 B | 25 800 | testowy zestaw tekstów | nie |
| `localisation/apptext_dbg_keys.loc` | `ec1206daf9229a147a543c8f41679858` | TextAsset 46501 B | 50 628 | testowy zestaw tekstów | nie |
| `localisation/apptext_dbg_long_single.loc` | `0f9664ef739e03443ad4e178ab5f1c9b` | TextAsset 295699 B | 299 832 | testowy zestaw tekstów | nie |
| `localisation/apptext_dbg_long_words.loc` | `4a3bee0e4372e504c900f23b58171586` | TextAsset 781067 B | 785 200 | testowy zestaw tekstów | nie |
| `localisation/apptext_de.loc` | `4b8410fceb2dcb646a4abee450d1a653` | TextAsset 68260 B | 72 380 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_el.loc` | `0f00c7d65d1c3584eb97d00c5a0b8759` | TextAsset 103863 B | 107 984 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_en-us.loc` | `e00e28e7df4a44a469d619230925d631` | TextAsset 64527 B | 68 652 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_en.loc` | `5146e382154e379498d57ac8a4fe7ec9` | TextAsset 64555 B | 68 676 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_es-mx.loc` | `20ba64e26adf3d9409e1a5e4d90fb573` | TextAsset 68830 B | 72 956 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_es.loc` | `c22e4c75976137c4ea6b471bd8842514` | TextAsset 68625 B | 72 748 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_fi.loc` | `b2476e380e9c1364cbce06776d28a0c8` | TextAsset 66966 B | 71 088 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_fr-ca.loc` | `70d0e52caab358642b6833a1a982ecc2` | TextAsset 70690 B | 74 816 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_fr.loc` | `2e00e3da176f9c648ac1bc1933f5a994` | TextAsset 70683 B | 74 804 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_gbr.loc` | `02284676ac6183942892f19594261deb` | TextAsset 64675 B | 68 796 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_hu.loc` | `e8ca3e41bc084cc4183f9ce5b37c7a9f` | TextAsset 70013 B | 74 136 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_it.loc` | `06eca3951bcb3264d9f5be606966ad68` | TextAsset 69497 B | 73 620 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_nl.loc` | `f976cec8ad28cd740acc00b2ba344248` | TextAsset 65432 B | 69 552 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_no.loc` | `56bb35c40b17489428da170bd50187b2` | TextAsset 64998 B | 69 120 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_pl.loc` | `450437dd5a9f6464a99a076ee614dae0` | TextAsset 71587 B | 75 708 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_pt-br.loc` | `2c0598d9f3aa36e40b8327e5d4408ea0` | TextAsset 68592 B | 72 716 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_pt.loc` | `d555129303b4e1e458afa0ff9593339c` | TextAsset 67930 B | 72 052 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_ru.loc` | `607df30b4caf2db489d0551cdab3f35a` | TextAsset 99588 B | 103 708 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_sv.loc` | `3c430873e739faf4d87aad3206754c59` | TextAsset 63465 B | 67 588 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/apptext_tr.loc` | `c7dce8edf14118e45887717d8a78d7ec` | TextAsset 69085 B | 73 208 | teksty interfejsu i pytań (TSV) | tak (wybrane języki) |
| `localisation/locdatagetscopiedhereatbuildtime` | `e4cb2a86d5ce73945bd872acc7fa7f87` | TextAsset 0 B | 4 136 | pusty znacznik kompilacji | nie |
| `localisedlogoimages/mainlogo_ar` | `46a4a847ce523fb45a388abcf972aac5` | Texture2D 1024x512 ETC2_RGBA8 | 703 288 | logo | tak (wybrane języki) |
| `localisedlogoimages/mainlogo_de` | `07629a34ea44450458e3541a0bcfd904` | Texture2D 256x163 RGBA32 | 171 112 | logo | tak (wybrane języki) |
| `localisedlogoimages/mainlogo_el` | `4a9bc6b26a8e4f44491ae592e7793a32` | Texture2D 256x163 RGBA32 | 171 112 | logo | tak (wybrane języki) |
| `localisedlogoimages/mainlogo_en` | `42e49ab9051de5d4b830c2e373d87d1e` | Texture2D 256x163 RGBA32 | 171 112 | logo | tak (wybrane języki) |
| `localisedlogoimages/mainlogo_enus` | `a9744da9d0f7ac04c9f82e6e0c5a10f7` | Texture2D 256x163 RGBA32 | 171 116 | logo | tak (wybrane języki) |
| `localisedlogoimages/mainlogo_es` | `e29f8162b849af5498d9c00ab76797ac` | Texture2D 256x163 RGBA32 | 171 112 | logo | tak (wybrane języki) |
| `localisedlogoimages/mainlogo_esmx` | `b8ac16024f528c349a038e5ebef6dd9a` | Texture2D 256x163 RGBA32 | 171 116 | logo | tak (wybrane języki) |
| `localisedlogoimages/mainlogo_it` | `b04eb1881357dfb4180cb7f1870594db` | Texture2D 256x163 RGBA32 | 171 112 | logo | tak (wybrane języki) |
| `localisedlogoimages/mainlogo_pl` | `14021a6520c329d4ab321fda783c17ca` | Texture2D 256x163 RGBA32 | 171 112 | logo | tak (wybrane języki) |
| `localisedlogoimages/mainlogo_pt` | `4044be956a03feb478940eacac7b3d0f` | Texture2D 256x163 RGBA32 | 171 112 | logo | tak (wybrane języki) |
| `localisedlogoimages/mainlogo_ptbr` | `65708938b2d768442bed5ca922851de2` | Texture2D 256x163 RGBA32 | 171 116 | logo | tak (wybrane języki) |
| `localisedlogoimages/mainlogo_ru` | `bcbf51f0e324ff3479c0914a3d61271f` | Texture2D 256x163 RGBA32 | 171 112 | logo | tak (wybrane języki) |
| `localisedlogoimages/mainlogonoglitter_ar` | `93cf5cd3f02e3874ea016f6317203007` | Texture2D 1024x512 ETC2_RGBA8 | 703 296 | logo bez brokatu | tak (wybrane języki) |
| `localisedlogoimages/mainlogonoglitter_de` | `54adb46329c9dab4995dd2ef84697d99` | Texture2D 898x571 RGBA32 | 2 055 240 | logo bez brokatu | tak (wybrane języki) |
| `localisedlogoimages/mainlogonoglitter_el` | `26550d5e6e55575458c8a5bab00dbb88` | Texture2D 898x571 RGBA32 | 2 055 240 | logo bez brokatu | tak (wybrane języki) |
| `localisedlogoimages/mainlogonoglitter_en` | `2fa6c4e1f944c6b4db7c48465e6f3a8c` | Texture2D 898x571 RGBA32 | 2 055 240 | logo bez brokatu | tak (wybrane języki) |
| `localisedlogoimages/mainlogonoglitter_enus` | `25ca0c13d30f3c3478d26c54c08806f0` | Texture2D 898x571 RGBA32 | 2 055 244 | logo bez brokatu | tak (wybrane języki) |
| `localisedlogoimages/mainlogonoglitter_es` | `1e63d5a033126634587729ff37a68ee1` | Texture2D 898x571 RGBA32 | 2 055 240 | logo bez brokatu | tak (wybrane języki) |
| `localisedlogoimages/mainlogonoglitter_esmx` | `a6af40a0f72bfc44081a46619ffb14a7` | Texture2D 898x571 RGBA32 | 2 055 244 | logo bez brokatu | tak (wybrane języki) |
| `localisedlogoimages/mainlogonoglitter_it` | `aec104bdc2e54cf49aa6453488764629` | Texture2D 898x571 RGBA32 | 2 055 240 | logo bez brokatu | tak (wybrane języki) |
| `localisedlogoimages/mainlogonoglitter_pl` | `7eed46c7ba241dd4387edca926374a92` | Texture2D 898x571 RGBA32 | 2 055 240 | logo bez brokatu | tak (wybrane języki) |
| `localisedlogoimages/mainlogonoglitter_pt` | `ff98692d8ca485c4e9f29208d317002f` | Texture2D 898x571 RGBA32 | 2 055 240 | logo bez brokatu | tak (wybrane języki) |
| `localisedlogoimages/mainlogonoglitter_ptbr` | `268000dec6bc70b4fa61db015a6591cf` | Texture2D 898x571 RGBA32 | 2 055 244 | logo bez brokatu | tak (wybrane języki) |
| `localisedlogoimages/mainlogonoglitter_ru` | `2f927bad2d2837147bdd36e56a446ccd` | Texture2D 898x571 RGBA32 | 2 055 240 | logo bez brokatu | tak (wybrane języki) |
| `runtimebuildversion/version` | `09bdb29876146604bae43bfa7196e04f` | TextAsset 21 B | 4 136 | numer kompilacji | nie |
| `scecompanionutilresorce.bundle/all_common_native_background` | `08fb50221757c4e278e7b79423406424` | Texture2D 32x32 ETC_RGB4 | 4 912 | interfejs biblioteki Companion Util | nie |
| `scecompanionutilresorce.bundle/all_common_native_background~ipad` | `d4ad06e4d8a4d489993a9c0a154e55ec` | Texture2D 32x32 ETC_RGB4 | 4 920 | interfejs biblioteki Companion Util | nie |
| `scecompanionutilresorce.bundle/common_native_header_landscape` | `8abe3910dc31140a6bb24892e78b820a` | Texture2D 32x4 ETC2_RGBA8 | 4 492 | interfejs biblioteki Companion Util | nie |
| `scecompanionutilresorce.bundle/common_native_header_landscape~ipad` | `255381f36a744469180ec73c5cb6cd02` | Texture2D 32x2 RGBA32 | 4 604 | interfejs biblioteki Companion Util | nie |
| `scecompanionutilresorce.bundle/common_native_header_portrait` | `1bd946c7fbea24e189405d26a8e4b4e8` | Texture2D 32x4 ETC2_RGBA8 | 4 492 | interfejs biblioteki Companion Util | nie |
| `scecompanionutilresorce.bundle/common_native_header_portrait~ipad` | `effa9a7bfec924b13bb264134e39a08b` | Texture2D 32x2 RGBA32 | 4 604 | interfejs biblioteki Companion Util | nie |
| `scecompanionutilresorce.bundle/common_native_separator_h` | `3920ebec4866f46a59bbd13f86533854` | Texture2D 32x1 RGBA32 | 4 468 | interfejs biblioteki Companion Util | nie |
| `scecompanionutilresorce.bundle/common_native_separator_h~ipad` | `ef1727b78e6da4faeb587ea87de2d16d` | Texture2D 32x1 RGBA32 | 4 472 | interfejs biblioteki Companion Util | nie |
| `scecompanionutilresorce.bundle/common_native_separator_v` | `eaea90c3388bb438cbf02ba2c7d17d49` | Texture2D 32x1 RGBA32 | 4 468 | interfejs biblioteki Companion Util | nie |
| `scecompanionutilresorce.bundle/common_native_separator_v~ipad` | `cd3fee37d87b24e0d89ec3c861d2e887` | Texture2D 32x1 RGBA32 | 4 472 | interfejs biblioteki Companion Util | nie |
| `scecompanionutilresorce.bundle/phone_loading` | `3b4083ec33eba47d8838f0ac5c1cafee` | Texture2D 32x32 ETC2_RGBA8 | 5 596 | interfejs biblioteki Companion Util | nie |
| `scecompanionutilresorce.bundle/phone_login_passcode_asterisk` | `65d99497a8dab44d5abf66399522350c` | Texture2D 32x32 ETC2_RGBA8 | 5 612 | interfejs biblioteki Companion Util | nie |
| `scecompanionutilresorce.bundle/phone_osk_exclamationmark` | `40bedfd95035147459f44e7f03d7c624` | Texture2D 32x32 ETC2_RGBA8 | 5 608 | interfejs biblioteki Companion Util | nie |
| `scecompanionutilresorce.bundle/thumbnail` | `9fbabd209051c4016b9a91f18655d0c1` | Texture2D 32x32 ETC2_RGBA8 | 5 592 | interfejs biblioteki Companion Util | nie |
| `shaders/camerafeed/camfeed levelled` | `14191af4f70cf4441b17d2acd88eb69f` | Shader  | 9 788 | shader Unity | do odtworzenia |
| `shaders/camerafeed/camfeed normal` | `5428e185f36ad4147853cb3c2d31f59b` | Shader  | 8 644 | shader Unity | do odtworzenia |
| `shaders/camerafeed/camfeed normal 1` | `2892ba5ea3be97e4fb19f4cb74067495` | Shader  | 9 040 | shader Unity | do odtworzenia |
| `shaders/camerafeed/camfeed normal 2` | `f96a8a3cc29839945bea9cea3553a736` | Shader  | 9 272 | shader Unity | do odtworzenia |
| `shaders/camerafeed/camfeed normal 3` | `2a9f5d6e583f0694ca3d25b1aa64bb63` | Shader  | 9 488 | shader Unity | do odtworzenia |
| `shaders/camerafx/camfx lumpymap 1015 smooth2` | `0672ac2da778e0543b5807b40715621e` | Shader  | 9 208 | shader Unity | do odtworzenia |
| `shaders/camerafx/camfx lumpymap 1015 smooth2 1` | `b780138c52ba6a8468a3987641a5baa2` | Shader  | 9 600 | shader Unity | do odtworzenia |
| `shaders/camerafx/camfx lumpymap 1015 smooth2 2` | `27b04ad29ffc95844af14a214237daed` | Shader  | 9 844 | shader Unity | do odtworzenia |
| `shaders/camerafx/camfx lumpymap 1015 smooth2 3` | `a6edf80193402894f8b2340fcfcfcef4` | Shader  | 10 048 | shader Unity | do odtworzenia |
| `shaders/camerafx/camfx lumpymap 1015 smooth4` | `2737f58a96b01e74a89bd85f640029ee` | Shader  | 9 548 | shader Unity | do odtworzenia |
| `shaders/camerafx/camfx mirror` | `7a621b48cd2e6cc428f41edf17e1e8ba` | Shader  | 8 664 | shader Unity | do odtworzenia |
| `shaders/camerafx/camfx mirror 1` | `ace8ad9d3c4546c478fa1d0de6ab5f65` | Shader  | 9 048 | shader Unity | do odtworzenia |
| `shaders/camerafx/camfx mirror 2` | `faa7451a07f96904d953eb75e1195518` | Shader  | 9 316 | shader Unity | do odtworzenia |
| `shaders/camerafx/camfx mirror 3` | `38cc0a8f580ad5f4d90d8218b34c7d09` | Shader  | 9 516 | shader Unity | do odtworzenia |
| `shaders/camerafx/camfx mirror smoothcentre` | `7a1c751a6e4f85e4fbbd6978101b5209` | Shader  | 9 200 | shader Unity | do odtworzenia |
| `shaders/camerafx/camfx mirror smoothcentre 1` | `32210f37de89c144c9f0387fc52d86bf` | Shader  | 9 528 | shader Unity | do odtworzenia |
| `shaders/camerafx/camfx mirror smoothcentre 2` | `81856463065749d4f956993802d0e0cc` | Shader  | 9 784 | shader Unity | do odtworzenia |
| `shaders/camerafx/camfx mirror smoothcentre 3` | `9b084abc086de4b40ba3f490e41dfae3` | Shader  | 9 996 | shader Unity | do odtworzenia |
| `shaders/debug/unlit - ice cracks testing` | `08bb68caa1934824fa9716025a5a5ee0` | Shader  | 11 880 | shader Unity | do odtworzenia |
| `shaders/debug/unlit - texture slider` | `7661af75824e9414192490a1de0d9fcc` | Shader  | 12 124 | shader Unity | do odtworzenia |
| `shaders/debug/unlitdebugtexturecolour` | `6c007c959a2984e40beb86e24974d474` | Shader  | 7 684 | shader Unity | do odtworzenia |
| `shaders/debug/unlitdebugtransparentcolour` | `7f00bbea8ead50d47aca98a72a1a76e9` | Shader  | 8 056 | shader Unity | do odtworzenia |
| `shaders/facedetection/debugfacedetails` | `b662f99dcc6539848a32cb466d4dde34` | Shader  | 7 684 | shader Unity | do odtworzenia |
| `shaders/facedetection/debugflip` | `5b4002dea616f854590bd270197ade4f` | Shader  | 7 972 | shader Unity | do odtworzenia |
| `shaders/facedetection/facecomposite_mask` | `b547b03d80c42494690050540260228d` | Shader  | 9 344 | shader Unity | do odtworzenia |
| `shaders/facedetection/facecomposite_multilayer_mask` | `6de07c5aa4120be4d8f851acf91ff399` | Shader  | 8 012 | shader Unity | do odtworzenia |
| `shaders/facedetection/facecomposite_simple` | `7e98a109fffa7d047b90df5424122c98` | Shader  | 8 712 | shader Unity | do odtworzenia |
| `shaders/facedetection/faceoverlay` | `f809818c584f914469d5b35e3ace471b` | Shader  | 9 852 | shader Unity | do odtworzenia |
| `shaders/facedetection/faceoverlay_mask_geometry` | `93493c70716d5a149a3efdc05763e2e1` | Shader  | 9 232 | shader Unity | do odtworzenia |
| `shaders/facedetection/faceoverlaymorph` | `f268bc0e6f7f1bc49add5a8804065dba` | Shader  | 10 532 | shader Unity | do odtworzenia |
| `shaders/facedetection/faceoverlaymorphrelative` | `2f4178aa77244fc469018f1344f02cc1` | Shader  | 11 792 | shader Unity | do odtworzenia |
| `shaders/facedetection/faceoverlaysamplerect` | `b5cae69291c0a1f40831f65226143871` | Shader  | 8 416 | shader Unity | do odtworzenia |
| `shaders/facedetection/facesimple` | `d4fcf45d83b1e0746901b33675ec8ce5` | Shader  | 8 392 | shader Unity | do odtworzenia |
| `shaders/facedetection/facetransformcolourshift` | `3588f14741be37b4cb2a2a9a5626b81e` | Shader  | 8 476 | shader Unity | do odtworzenia |
| `shaders/facedetection/facetransformcolourshift_facerect` | `4a53c13cb681fea40974a84924aaee9a` | Shader  | 9 036 | shader Unity | do odtworzenia |
| `shaders/faceprops/faceprop - blph cutout zwrite` | `7df3a09c3ee1f0c40884b15541ce2b9b` | Shader  | 39 840 | shader Unity | do odtworzenia |
| `shaders/faceprops/faceprop - blph cutout zwrite gen` | `3668bc058185ac140a934ab944995e1a` | Shader  | 38 796 | shader Unity | do odtworzenia |
| `shaders/faceprops/faceprop - blph transparent` | `61e5c6955bc33694598a1d6f18d27db2` | Shader  | 15 180 | shader Unity | do odtworzenia |
| `shaders/faceprops/faceprop - blph transparent gen` | `60af11d20994ab94abf9a5a3038feb1d` | Shader  | 15 116 | shader Unity | do odtworzenia |
| `shaders/faceprops/faceprop - blph transparent zwrite` | `b2b4fd972fbc7304e89a0df1c7f3fa8a` | Shader  | 15 184 | shader Unity | do odtworzenia |
| `shaders/faceprops/faceprop - blph transparent zwrite gen` | `1f2e935a6f87491489d61ea096058aac` | Shader  | 15 124 | shader Unity | do odtworzenia |
| `shaders/faceprops/faceprop - facemask` | `a5660bf92986b5140994acd8d8996a4b` | Shader  | 8 248 | shader Unity | do odtworzenia |
| `shaders/faceprops/faceprop - facemask a8` | `a2f35f157eb34f742b7de1a31b0dd2b9` | Shader  | 8 296 | shader Unity | do odtworzenia |
| `shaders/faceprops/faceprop - morphtex` | `f1e827495f2a02f4ba9a1d849dc91159` | Shader  | 8 028 | shader Unity | do odtworzenia |
| `shaders/faceprops/faceprop - morphtex megaback` | `eeaeae0a66065da4696482da83ed0078` | Shader  | 8 044 | shader Unity | do odtworzenia |
| `shaders/faceprops/faceprop - standard transparent` | `f0aaf5afdc2fab442a84995b5d671f54` | Shader  | 16 488 | shader Unity | do odtworzenia |
| `shaders/faceprops/faceprop - standard transparent gen` | `52902ad24deb6da4f87e2dd950f74c2d` | Shader  | 16 548 | shader Unity | do odtworzenia |
| `shaders/faceprops/faceprop - unlittransparent` | `c91c2f9adf8bbe24ba35a124be312cd7` | Shader  | 8 256 | shader Unity | do odtworzenia |
| `shaders/faceprops/faceprop - unlittransparent ignorez` | `4dd145baade616e4288a44f2d3f5d510` | Shader  | 8 264 | shader Unity | do odtworzenia |
| `shaders/faceprops/faceprop - unlittransparent ignorez rgb` | `8ae20a50c49123742818c98c513d8eec` | Shader  | 8 268 | shader Unity | do odtworzenia |
| `shaders/faceprops/faceprop - vignette` | `2f5a10f9ceb33184796f25f26b656a39` | Shader  | 8 464 | shader Unity | do odtworzenia |
| `shaders/faceprops/headrender` | `f09b1212392a10c43bff281871e96360` | Shader  | 11 092 | shader Unity | do odtworzenia |
| `shaders/faceprops/scientistbrain` | `eb7069da4ba6adf4fac0a867216612ed` | Shader  | 13 264 | shader Unity | do odtworzenia |
| `shaders/faceprops/scientistbraingen` | `4301d40f4fd4c9c4c85c9b143adc1833` | Shader  | 13 308 | shader Unity | do odtworzenia |
| `shaders/faceprops/scientisthead` | `82f6a779b6df3c9409f489cc7d16d0ed` | Shader  | 16 044 | shader Unity | do odtworzenia |
| `shaders/faceprops/scientistheadgen` | `cca0549ac396c114c8cee7ac112a69f5` | Shader  | 16 200 | shader Unity | do odtworzenia |
| `shaders/faceprops/scientistmask` | `4fcf474f769a3e9458e2f54eeb35c408` | Shader  | 13 160 | shader Unity | do odtworzenia |
| `shaders/faceprops/transparentdepthgeom` | `c4e411059f2a4784a8b10c5d2bd17627` | Shader  | 27 460 | shader Unity | do odtworzenia |
| `shaders/faceprops/transparentdepthgeomgen` | `bdeaacd7c3614124e845077367a8dcf3` | Shader  | 27 664 | shader Unity | do odtworzenia |
| `shaders/facetemplate/unlit - ar face template tint alpha8` | `42e55c5d82d7d8944a56f02f41836cb1` | Shader  | 11 524 | shader Unity | do odtworzenia |
| `shaders/freezepowerplay/freeze - maskedface` | `7b343f6bfa17c0d499fc3bcc8e311eee` | Shader  | 12 628 | shader Unity | do odtworzenia |
| `shaders/glitter/uiglitter` | `611b1320b01ac504b8e7a4a8ce65c139` | Shader  | 10 424 | shader Unity | do odtworzenia |
| `shaders/glitter/uiglitteropt` | `9728b956ffb8d0e40825539a1f3b63d5` | Shader  | 10 256 | shader Unity | do odtworzenia |
| `shaders/glitter/uiglitteropt2` | `7fc4387a4dd43f441bf3e3e4d4309657` | Shader  | 10 100 | shader Unity | do odtworzenia |
| `shaders/masking/uicirclemask` | `7e877480a7af9024bb54e89a5acebc44` | Shader  | 11 944 | shader Unity | do odtworzenia |
| `shaders/masking/unlit - maskedgrayscale` | `b333ad922af6323429052f323c8b5bce` | Shader  | 11 748 | shader Unity | do odtworzenia |
| `shaders/ngui/add/unlit - transparent colored add` | `c7bd004460aaafe4996c893010f441ff` | Shader  | 11 088 | shader Unity | do odtworzenia |
| `shaders/ngui/add/unlit - transparent colored add 1` | `625bb59360b4a024da5d858a22ffdabd` | Shader  | 11 460 | shader Unity | do odtworzenia |
| `shaders/ngui/add/unlit - transparent colored add 2` | `bc2081f74d13ccd44aa163ca67900122` | Shader  | 11 708 | shader Unity | do odtworzenia |
| `shaders/ngui/add/unlit - transparent colored add 3` | `63c5f2dd8c6f52b429c339f532c3f0b6` | Shader  | 11 952 | shader Unity | do odtworzenia |
| `shaders/ngui/add/unlit - transparent colored add a8` | `59cf4695beaead341be89c29acb3da26` | Shader  | 11 148 | shader Unity | do odtworzenia |
| `shaders/ngui/add/unlit - transparent colored add a8 1` | `b5154375fcfe94a4d965261404ae2b13` | Shader  | 11 512 | shader Unity | do odtworzenia |
| `shaders/ngui/add/unlit - transparent colored add a8 2` | `d35a4104654553346aab843370ee6bbe` | Shader  | 11 776 | shader Unity | do odtworzenia |
| `shaders/ngui/add/unlit - transparent colored add a8 3` | `c69a7a97c8937bf4fa15301d356a60bc` | Shader  | 11 992 | shader Unity | do odtworzenia |
| `shaders/ngui/avatarsprites/versatileavatarsprite` | `ece840cd9d9408a448f162602200351b` | Shader  | 12 492 | shader Unity | do odtworzenia |
| `shaders/ngui/circlemesh/uicirclemesh` | `35739b1c728fda049b3403b65134269f` | Shader  | 11 284 | shader Unity | do odtworzenia |
| `shaders/ngui/circlemesh/uicirclemesh a8` | `c76ba3ca2b46c6e43b4cf15d9b22379b` | Shader  | 11 428 | shader Unity | do odtworzenia |
| `shaders/ngui/circlemesh/uicirclemesh add` | `c85b4a5213cf1ee478f1c1bc4179a093` | Shader  | 11 288 | shader Unity | do odtworzenia |
| `shaders/ngui/circlemesh/uicirclemesh add a8` | `4ece1574e00eeef41b2d5b988b222e45` | Shader  | 11 432 | shader Unity | do odtworzenia |
| `shaders/ngui/colordodge/unlit - transparent colored color dodge` | `d37316b5cde1b8a4ab1b12d4246eebca` | Shader  | 11 400 | shader Unity | do odtworzenia |
| `shaders/ngui/multiply/unlit - transparent colored multiply` | `0da5c189a6dce484e837e0584157e305` | Shader  | 11 248 | shader Unity | do odtworzenia |
| `shaders/ngui/multiply/unlit - transparent colored multiply 1` | `929e42e7f145d0e4fa4075d6a4de3f7c` | Shader  | 11 552 | shader Unity | do odtworzenia |
| `shaders/ngui/multiply/unlit - transparent colored multiply 2` | `6f149f00ac16e5d418cc76bd39de8c5a` | Shader  | 11 824 | shader Unity | do odtworzenia |
| `shaders/ngui/multiply/unlit - transparent colored multiply 3` | `2e7145fc5f2873b45b0f3b5c00704dc0` | Shader  | 12 044 | shader Unity | do odtworzenia |
| `shaders/ngui/screen/unlit - transparent colored screen` | `ec8e868de3492284b92a9e14a22abdad` | Shader  | 11 504 | shader Unity | do odtworzenia |
| `shaders/ngui/screen/unlit - transparent colored screen 1` | `6d7d65576009d964f803ded0576c1ff4` | Shader  | 11 684 | shader Unity | do odtworzenia |
| `shaders/ngui/screen/unlit - transparent colored screen 2` | `1b8732c792c13f9408fc5dfcdb6e9444` | Shader  | 11 952 | shader Unity | do odtworzenia |
| `shaders/ngui/screen/unlit - transparent colored screen 3` | `e58a97608e2ea5449b9ede2e3469abc1` | Shader  | 12 176 | shader Unity | do odtworzenia |
| `shaders/ngui/tintmask/unlit - transparent colored tintmask` | `f434d1a9e19dc6c4fba2212a825d97fb` | Shader  | 11 496 | shader Unity | do odtworzenia |
| `shaders/ngui/unlit - transparent colored alpha8` | `8261a454fd2aa804e99e3733ec9094da` | Shader  | 11 132 | shader Unity | do odtworzenia |
| `shaders/ngui/unlit - transparent colored alpha8 1` | `3be845f7f1c33e54aa54ae9006e1e162` | Shader  | 11 520 | shader Unity | do odtworzenia |
| `shaders/ngui/unlit - transparent colored alpha8 2` | `715eea5b3a8be924ea8dd178121df5be` | Shader  | 11 788 | shader Unity | do odtworzenia |
| `shaders/ngui/unlit - transparent colored alpha8 3` | `b24b14c277516094fbdfdf627bfbd01d` | Shader  | 12 016 | shader Unity | do odtworzenia |
| `shaders/paintpowerplay/inactivepaint - bumpoverlay` | `d5b68d4134c3e5f43ba3965aab7e7db1` | Shader  | 8 732 | shader Unity | do odtworzenia |
| `shaders/posteffects/hardlightposteffect a8` | `25c1f1081f32a894db293d90954e184c` | Shader  | 8 724 | shader Unity | do odtworzenia |
| `shaders/posteffects/multiplyposteffect` | `1177e791e0a7a224d8fad9d494fea1ef` | Shader  | 8 168 | shader Unity | do odtworzenia |
| `shaders/posteffects/multiplyposteffect a8` | `69dce217597dc294aacb17dc233c0d96` | Shader  | 8 400 | shader Unity | do odtworzenia |
| `shaders/scratchpanel/bumpscratchpanel stencil` | `5e3f92022187f714da5260ec4a665e9f` | Shader  | 13 568 | shader Unity | do odtworzenia |
| `shaders/scratchpanel/bumpscratchpanelopt` | `fa57d4dce98a3ad42af79e257a13028b` | Shader  | 10 576 | shader Unity | do odtworzenia |
| `shaders/scratchpanel/scratchpanelscreenedoverlay` | `b2adcdce6658360419c461983dd104c6` | Shader  | 11 872 | shader Unity | do odtworzenia |
| `shaders/spiral/uisharpcircle` | `7ab1bbb7f2473b44cb0a39b2455cc094` | Shader  | 9 892 | shader Unity | do odtworzenia |
| `shaders/spiral/uispiral` | `68fe25b7e12b85546a8d783e8b57f611` | Shader  | 11 196 | shader Unity | do odtworzenia |
| `shaders/spiral/uispiralvopt` | `0e903400944c777429ff66e0723a9b3c` | Shader  | 10 504 | shader Unity | do odtworzenia |
| `shaders/spiral/uispiralvopttex` | `53556e71054085849a9358f8fcb71578` | Shader  | 10 452 | shader Unity | do odtworzenia |
| `shaders/spiral/uisunburst` | `6417145caf5769e41b3d5a44439556ac` | Shader  | 10 464 | shader Unity | do odtworzenia |
| `shaders/spiral/uisunburstvopt` | `12992db9a06f49c4a969dfb51a8317de` | Shader  | 9 760 | shader Unity | do odtworzenia |
| `shaders/spiral/uisunburstvopttex` | `359e85a5fa6ea244dba1c9af296b781f` | Shader  | 9 752 | shader Unity | do odtworzenia |
| `shaders/spiral/uisunburstvopttex 1` | `31356b705e8574643ac764a3449c8c57` | Shader  | 10 044 | shader Unity | do odtworzenia |
| `shaders/spiral/uisunburstvopttex 2` | `a522dedc54d97f149be31892552b451f` | Shader  | 10 308 | shader Unity | do odtworzenia |
| `shaders/spiral/uisunburstvopttex 3` | `c3bf983d053011d41bbb1030eb860b87` | Shader  | 10 528 | shader Unity | do odtworzenia |
| `shaders/transparent layered alpha8/unlit - transparent layered redalpha` | `cfbe4f71cead171438d1f744101b43c1` | Shader  | 11 904 | shader Unity | do odtworzenia |
| `shaders/transparent layered alpha8/unlit - transparent layered redalpha 1` | `8490349eb8397d043b6637524e484f78` | Shader  | 12 240 | shader Unity | do odtworzenia |
| `shaders/transparent layered alpha8/unlit - transparent layered redalpha 2` | `ca5a910e737282f4b865364005edb823` | Shader  | 12 492 | shader Unity | do odtworzenia |
| `shaders/transparent layered alpha8/unlit - transparent layered redalpha 3` | `c059500cdc98d8246872a3e1ea6dd306` | Shader  | 12 764 | shader Unity | do odtworzenia |
| `shaders/unlit - premultiplied colored` | `ed5591596df551e4c8f4b05ce88a7a07` | Shader  | 11 096 | shader Unity | do odtworzenia |
| `shaders/unlit - premultiplied colored (textureclip)` | `773952d1ab5b7714392cdc5473b20244` | Shader  | 8 464 | shader Unity | do odtworzenia |
| `shaders/unlit - premultiplied colored 1` | `93c84009f8f004b4f84697c8cb12dd63` | Shader  | 8 564 | shader Unity | do odtworzenia |
| `shaders/unlit - premultiplied colored 2` | `65ca32170bb371f459991a5d7696a9ba` | Shader  | 8 836 | shader Unity | do odtworzenia |
| `shaders/unlit - premultiplied colored 3` | `5e82b392f79aa394fb1a579743600d5f` | Shader  | 9 044 | shader Unity | do odtworzenia |
| `shaders/unlit - text` | `773417da4aa1b46409bd1e7574dcb251` | Shader  | 11 100 | shader Unity | do odtworzenia |
| `shaders/unlit - text (textureclip)` | `eec9c90e5acd4d74d9e021119fc70cf8` | Shader  | 8 384 | shader Unity | do odtworzenia |
| `shaders/unlit - text 1` | `9f39f1d1f2f3ee04bb793082eee05819` | Shader  | 8 524 | shader Unity | do odtworzenia |
| `shaders/unlit - text 2` | `37590480333382341b5007dec2a032c6` | Shader  | 8 776 | shader Unity | do odtworzenia |
| `shaders/unlit - text 3` | `27275fc7df2ec0346ba12831e6a01345` | Shader  | 9 000 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent 2sided` | `f6a6d37672c987b4888c1722bb0d4139` | Shader  | 11 116 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent alpha8` | `8fa13f1ba3ac441eb80843a6712ad693` | Shader  | 11 156 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent colored` | `e75727d9555d9d14ca51d91908c681bc` | Shader  | 11 084 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent colored (packed) (textureclip)` | `e37f44f1a08cf594fb6b3919774527ed` | Shader  | 8 804 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent colored (textureclip)` | `720c2c242cde13e4188964c550502b5e` | Shader  | 8 416 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent colored 1` | `cf9ebc36d43f657468fecb524763e3bc` | Shader  | 11 456 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent colored 2` | `1682092270f88d04bb434756a984ea87` | Shader  | 11 704 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent colored 3` | `7c0a1aa668787ad42a48d1a535825520` | Shader  | 11 948 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent desaturate` | `f2a62de443e87cb4f80072254233022f` | Shader  | 11 536 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent masked` | `9300d87db4ad0b0439f6fb97c3ce8ccf` | Shader  | 11 360 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent masked 1` | `2cd1f5408130bdc4cbcf8c8fab8efd21` | Shader  | 11 656 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent masked 2` | `c6f11eb0ceeb5e044b3199208e1a99bf` | Shader  | 11 936 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent masked 3` | `222c64d503379884db00185ebbe08590` | Shader  | 12 148 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent multiply masked` | `c2df89d32082c1b48ac374981a02790f` | Shader  | 11 484 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent packed` | `f3fd145b191cf4040ac6b55cda352a53` | Shader  | 8 488 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent packed 1` | `182695e850938314fa6675a8926ad9ee` | Shader  | 8 796 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent packed 2` | `f4f0faf73e6bf89419cf29b611f29ade` | Shader  | 9 076 | shader Unity | do odtworzenia |
| `shaders/unlit - transparent packed 3` | `d1ba9e7ba321b2c4d97f6a19f1deab6a` | Shader  | 9 296 | shader Unity | do odtworzenia |

## 3. Obiekty wewnątrz `sharedassets*.assets`

Rozmiar dotyczy obiektu w pliku. Pominięto siatki, materiały i GameObjecty.

| Plik (`assets/bin/Data/`) | Obiekt | Format | Rozmiar | Rola |
|---|---|---|---:|---|
| `sharedassets0.assets.split*` | `sonyPresents_GBR` | Texture2D 1024x256 RGB24 | 786 540 | logo |
| `sharedassets0.assets.split*` | `Font Texture` | Texture2D 0x0 RGBA32 | 104 | tekstura czcionki |
| `sharedassets0.assets.split*` | `Font Texture` | Texture2D 0x0 RGBA32 | 104 | tekstura czcionki |
| `sharedassets0.assets.split*` | `(bez nazwy)` | Shader  | 14 048 | shader |
| `sharedassets0.assets.split*` | `(bez nazwy)` | Shader  | 3 816 | shader |
| `sharedassets0.assets.split*` | `Museo Cyrl 700` | Font  | 111 505 | czcionka |
| `sharedassets0.assets.split*` | `CaeciliaET-Bold` | Font  | 316 945 | czcionka |
| `sharedassets1.assets.split*` | `Default-Checker` | Texture2D 64x64 RGB24 | 16 492 | zastępczy |
| `sharedassets1.assets.split*` | `Wizard_SparkleRetro_Particle` | Texture2D 512x512 ETC2_RGBA8Crunched | 16 352 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `HotDog_Particle_SauceBlob` | Texture2D 128x128 ETC2_RGBA8 | 16 504 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `PaintBit04_faceMask` | Texture2D 318x292 Alpha8 | 92 968 | Power Play: farba |
| `sharedassets1.assets.split*` | `Mountaineer_SnowBounce_Particle` | Texture2D 128x128 ETC2_RGBA8 | 21 996 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Cowgirl_Hat_Albedo` | Texture2D 512x512 ETC2_RGBA8 | 262 256 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Scientist_Atoms_TrailGradient` | Texture2D 512x32 ETC2_RGBA8 | 16 508 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `VFX_LoverHearts_Inside_Drawn` | Texture2D 128x128 ETC2_RGBA8 | 21 992 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Scientist_Trail3D_DiffuseAlpha` | Texture2D 256x256 ETC2_RGBA8 | 65 660 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Spaceman_Clothes_Normal` | Texture2D 256x256 RGB24 | 262 260 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Scientist_Head_Mask` | Texture2D 512x512 ETC2_RGBA8 | 349 664 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Scientist_Clothing_Normal` | Texture2D 512x512 RGB24 | 786 552 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `LUT_Spaceman` | Texture2D 1024x32 RGB24 | 98 408 | korekcja kolorów |
| `sharedassets1.assets.split*` | `CritterRibbonMask` | Texture2D 256x256 ETC2_RGBA8 | 87 520 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `AstronautBulge` | Texture2D 480x640 RGBA32 | 1 228 908 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Cowgirl_Hat_Normal` | Texture2D 512x512 RGB24 | 786 544 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Spaceman_Clothes_Albedo` | Texture2D 512x512 ETC_RGB4 | 174 892 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Spaceman_Clothes_Spec` | Texture2D 128x128 ETC_RGB4 | 8 308 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Spaceman_Props_Spec` | Texture2D 256x256 ETC_RGB4 | 32 880 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `PaintSplat04_nrm` | Texture2D 256x159 RGB24 | 122 220 | Power Play: farba |
| `sharedassets1.assets.split*` | `HotDogBulge` | Texture2D 480x640 RGBA32 | 1 228 904 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Scientist_Clothing_Albedo` | Texture2D 512x512 ETC_RGB4 | 174 896 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `SpaceMan_Moustache` | Texture2D 256x256 ETC2_RGBA8 | 65 648 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Scientist_Particle_Rings` | Texture2D 256x256 ETC2_RGBA8 | 65 652 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `ice_cracks` | Texture2D 1024x512 ETC2_RGBA8 | 699 192 | Power Play: lód |
| `sharedassets1.assets.split*` | `VFX_LoverHearts_Drawn` | Texture2D 512x512 ETC2_RGBA8 | 349 668 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Scientist_Nose_Tex` | Texture2D 256x256 ETC2_RGBA8 | 87 520 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Freeze4` | Texture2D 1024x512 ETC2_RGBA8 | 524 388 | Power Play: lód |
| `sharedassets1.assets.split*` | `WIZARD_ACCESSORIES_Normal` | Texture2D 512x512 RGB24 | 786 552 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `VFX_Cowgirl_CameraSpecks01` | Texture2D 128x128 ETC2_RGBA8 | 16 504 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `ExplosionTiny` | Texture2D 128x128 Alpha8 | 16 492 | Power Play: bomba |
| `sharedassets1.assets.split*` | `PaintSplat01_nrm` | Texture2D 256x158 RGB24 | 121 452 | Power Play: farba |
| `sharedassets1.assets.split*` | `Princess_Cap_SpecRim` | Texture2D 512x512 ETC_RGB4 | 131 184 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `PaintBit01` | Texture2D 272x262 RGBA32 | 285 160 | Power Play: farba |
| `sharedassets1.assets.split*` | `PaintSplat02_nrm` | Texture2D 256x145 RGB24 | 111 468 | Power Play: farba |
| `sharedassets1.assets.split*` | `WishLogo` | Texture2D 645x505 Alpha8 | 325 828 | logo |
| `sharedassets1.assets.split*` | `HotDog_Cloth_Normal` | Texture2D 512x512 RGB24 | 786 544 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `HotDog_Cloth_Albedo` | Texture2D 512x512 ETC_RGB4 | 174 888 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `LUT_Cowgirl` | Texture2D 1024x32 RGB24 | 98 408 | korekcja kolorów |
| `sharedassets1.assets.split*` | `PaintBit01_nrm` | Texture2D 272x262 RGB24 | 213 900 | Power Play: farba |
| `sharedassets1.assets.split*` | `LUT_PassPlayWinner` | Texture2D 1024x32 RGB24 | 98 416 | korekcja kolorów |
| `sharedassets1.assets.split*` | `HotDog_Moustache` | Texture2D 256x256 ETC2_RGBA8 | 65 644 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `VFX_Cowgirl_Noise01` | Texture2D 256x256 ETC2_RGBA8 | 65 648 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `PaintSplat02` | Texture2D 512x291 RGBA32 | 596 072 | Power Play: farba |
| `sharedassets1.assets.split*` | `LUT_Mountaineer` | Texture2D 1024x32 RGB24 | 98 412 | korekcja kolorów |
| `sharedassets1.assets.split*` | `LUT_Wizard` | Texture2D 1024x32 RGB24 | 98 408 | korekcja kolorów |
| `sharedassets1.assets.split*` | `Princess_Cap_Normal` | Texture2D 512x512 RGB24 | 786 544 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `ScientistMask` | Texture2D 512x512 ETC2_RGBA8 | 262 252 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Photo_Mask` | Texture2D 48x64 Alpha8 | 3 176 | zdjęcie końcowe |
| `sharedassets1.assets.split*` | `fullScreenFlash` | Texture2D 64x128 RGBA32 | 32 876 | efekt lub element interfejsu |
| `sharedassets1.assets.split*` | `Explosion` | Texture2D 512x512 Alpha8 | 262 248 | Power Play: bomba |
| `sharedassets1.assets.split*` | `Spaceman_Moons_Albedo` | Texture2D 128x128 ETC_RGB4 | 8 308 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Scientist_Particle_Glow` | Texture2D 256x256 ETC2_RGBA8 | 65 652 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `GUISharedNewAtlas` | Texture2D 2048x2048 Alpha8 | 5 592 520 | atlas interfejsu |
| `sharedassets1.assets.split*` | `Glitter_Sparkle_Particle` | Texture2D 256x256 ETC2_RGBA8 | 87 524 | efekt lub element interfejsu |
| `sharedassets1.assets.split*` | `HotDog_Head_Spec` | Texture2D 32x32 ETC_RGB4 | 620 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `AR_FaceTemplate` | Texture2D 615x838 Alpha8 | 515 480 | efekt lub element interfejsu |
| `sharedassets1.assets.split*` | `Scientist_Coat_Normal` | Texture2D 512x512 RGB24 | 1 048 692 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `FullScreenGrain` | Texture2D 512x512 ETC_RGB4 | 131 180 | efekt lub element interfejsu |
| `sharedassets1.assets.split*` | `LUT_Princess` | Texture2D 1024x32 RGB24 | 98 408 | korekcja kolorów |
| `sharedassets1.assets.split*` | `WizardMask` | Texture2D 512x512 ETC2_RGBA8 | 262 248 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Spaceman_Helmet_Plane` | Texture2D 256x256 RGBA32 | 262 260 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Hair_Strips_Normal` | Texture2D 512x512 RGB24 | 786 544 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Font Texture` | Texture2D 0x0 RGBA32 | 104 | tekstura czcionki |
| `sharedassets1.assets.split*` | `GUIKipVersatile` | Texture2D 1024x1024 ETC2_RGBA8 | 1 398 236 | atlas interfejsu |
| `sharedassets1.assets.split*` | `Spaceman_Props_Normal` | Texture2D 512x512 RGB24 | 786 548 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `ScientistGlitterMap` | Texture2D 512x512 ETC_RGB4 | 131 184 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Spaceman_Background_Base` | Texture2D 1024x1024 ETC_RGB4 | 524 404 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `BlankCameraFeed` | Texture2D 32x32 ETC_RGB4 | 804 | efekt lub element interfejsu |
| `sharedassets1.assets.split*` | `Hotdog_Background_Objects` | Texture2D 512x512 ETC_RGB4 | 131 192 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Scientist_Clothing_Spec` | Texture2D 512x512 ETC_RGB4 | 131 188 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Hair_Strips_Albedo` | Texture2D 256x256 ETC2_RGBA8 | 87 520 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Mountaineer_Props_Normal` | Texture2D 512x512 RGB24 | 786 548 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `GUIAdditive` | Texture2D 1024x512 Alpha8 | 699 156 | atlas interfejsu |
| `sharedassets1.assets.split*` | `Spaceman_Moons_Normal` | Texture2D 128x128 RGB24 | 49 268 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `SCI_HEAD_Albedo` | Texture2D 256x256 ETC2_RGBA8 | 65 644 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `ExplosionCloudMask` | Texture2D 256x256 Alpha8 | 65 648 | Power Play: bomba |
| `sharedassets1.assets.split*` | `GeneralARShadow` | Texture2D 256x256 ETC2_RGBA8 | 87 516 | efekt lub element interfejsu |
| `sharedassets1.assets.split*` | `iconLookAtTv` | Texture2D 512x512 Alpha8 | 262 248 | efekt lub element interfejsu |
| `sharedassets1.assets.split*` | `LoverMask` | Texture2D 512x512 ETC2_RGBA8 | 262 248 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Lover_Props_Albedo` | Texture2D 512x512 ETC2_RGBA8 | 262 256 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `WIZARD_HAIR_Spec` | Texture2D 32x32 ETC_RGB4 | 620 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Princess_Cap_Albedo` | Texture2D 512x512 ETC_RGB4 | 174 888 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `PaintShine` | Texture2D 400x230 Alpha8 | 92 104 | Power Play: farba |
| `sharedassets1.assets.split*` | `PhotoMaskWin` | Texture2D 512x512 ETC2_RGBA8 | 349 656 | zdjęcie końcowe |
| `sharedassets1.assets.split*` | `PaintSplat04` | Texture2D 512x317 RGBA32 | 649 320 | Power Play: farba |
| `sharedassets1.assets.split*` | `PassPlayWinner_Particle_1` | Texture2D 128x128 ETC2_RGBA8 | 21 992 | zdjęcie końcowe |
| `sharedassets1.assets.split*` | `Hotdog_Background_Base` | Texture2D 512x512 ETC_RGB4 | 131 188 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `LUT_HotDog` | Texture2D 1024x32 RGB24 | 98 408 | korekcja kolorów |
| `sharedassets1.assets.split*` | `HotDog_HardSurface_Normal` | Texture2D 256x256 RGB24 | 196 728 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `GUIKipARGB` | Texture2D 2048x2048 ETC2_RGBA8 | 5 592 536 | atlas interfejsu |
| `sharedassets1.assets.split*` | `WhiteSquare` | Texture2D 32x32 RGB24 | 3 176 | zastępczy |
| `sharedassets1.assets.split*` | `Cowgirl_Hat_Spec` | Texture2D 512x512 ETC_RGB4 | 174 884 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Scientist_Particle_Equations` | Texture2D 512x512 ETC2_RGBA8 | 349 672 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `placeholderPerson` | Texture2D 90x120 RGB24 | 32 512 | zastępczy |
| `sharedassets1.assets.split*` | `placeholderPersonSq` | Texture2D 90x90 RGB24 | 24 412 | zastępczy |
| `sharedassets1.assets.split*` | `Freeze1` | Texture2D 1024x512 ETC2_RGBA8 | 524 388 | Power Play: lód |
| `sharedassets1.assets.split*` | `Freeze5` | Texture2D 1024x512 ETC2_RGBA8 | 524 388 | Power Play: lód |
| `sharedassets1.assets.split*` | `HotDog_HardSurface_Albedo` | Texture2D 512x512 ETC_RGB4 | 174 896 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `WIZARD_ACCESSORIES_Spec` | Texture2D 256x256 ETC_RGB4 | 32 884 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Scientist_Coat_Albedo` | Texture2D 512x512 ETC_RGB4 | 174 892 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `VFX_Cowgirl_CameraScratches01` | Texture2D 512x512 ETC2_RGBA8 | 262 268 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `PaintBit02_nrm` | Texture2D 267x259 RGB24 | 207 568 | Power Play: farba |
| `sharedassets1.assets.split*` | `PaintBit04_nrm` | Texture2D 318x292 RGB24 | 278 676 | Power Play: farba |
| `sharedassets1.assets.split*` | `WIZARD_HAIR_Albedo` | Texture2D 256x256 ETC2_RGBA8 | 65 648 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `PaintSplat03_nrm` | Texture2D 256x144 RGB24 | 110 700 | Power Play: farba |
| `sharedassets1.assets.split*` | `SIG-Logo-White-2016 40percent` | Texture2D 683x322 Alpha8 | 220 052 | logo |
| `sharedassets1.assets.split*` | `HotDog_Particle_SweatDrip6Frame` | Texture2D 512x512 ETC2_RGBA8 | 349 676 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Lover_Props_Spec` | Texture2D 256x256 ETC_RGB4 | 32 876 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Hotdog_Background_NeonSign` | Texture2D 256x256 ETC2_RGBA8 | 65 656 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `PaintBit04` | Texture2D 318x292 RGBA32 | 371 528 | Power Play: farba |
| `sharedassets1.assets.split*` | `GuiKipTintMaskAtlas` | Texture2D 1024x1024 ETC2_RGBA8 | 1 398 240 | atlas interfejsu |
| `sharedassets1.assets.split*` | `LUT_PassPlayLoser` | Texture2D 1024x32 RGB24 | 98 416 | korekcja kolorów |
| `sharedassets1.assets.split*` | `placeholderSquare` | Texture2D 16x16 RGB24 | 880 | zastępczy |
| `sharedassets1.assets.split*` | `Scientist_Background_Base` | Texture2D 1024x1024 ETC_RGB4 | 524 408 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `powerPlayTargetCircleMask` | Texture2D 288x288 Alpha8 | 83 064 | efekt lub element interfejsu |
| `sharedassets1.assets.split*` | `Wizard_Sparkle_Particle` | Texture2D 256x256 ETC2_RGBA8 | 87 524 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Mountaineer_Props_Spec` | Texture2D 512x512 ETC_RGB4 | 174 892 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Spaceman_Head_Spec` | Texture2D 32x32 ETC_RGB4 | 624 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `WIZARD_ACCESSORIES_Albedo` | Texture2D 1024x1024 ETC_RGB4 | 524 408 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `PyramidRectangle_Left` | Texture2D 515x182 RGBA32 | 375 036 | efekt lub element interfejsu |
| `sharedassets1.assets.split*` | `Freeze2` | Texture2D 1024x512 ETC2_RGBA8 | 524 388 | Power Play: lód |
| `sharedassets1.assets.split*` | `Lover_Props_Normal` | Texture2D 512x512 RGB24 | 786 544 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Pyramid` | Texture2D 2048x1024 ETC2_RGBA8 | 2 097 252 | efekt lub element interfejsu |
| `sharedassets1.assets.split*` | `CowgirlMask` | Texture2D 512x512 ETC2_RGBA8 | 262 248 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Scientist_Dot_Particle` | Texture2D 256x256 ETC2_RGBA8 | 65 652 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `PaintSplat03` | Texture2D 512x289 RGBA32 | 591 976 | Power Play: farba |
| `sharedassets1.assets.split*` | `SCI_HEAD_Spec` | Texture2D 256x256 ETC_RGB4 | 32 876 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `PaintBit02` | Texture2D 267x259 RGBA32 | 276 716 | Power Play: farba |
| `sharedassets1.assets.split*` | `GUIKipGlitter` | Texture2D 2048x2048 ETC2_RGBA8 | 5 592 540 | atlas interfejsu |
| `sharedassets1.assets.split*` | `PaintSplat01` | Texture2D 512x317 RGBA32 | 649 320 | Power Play: farba |
| `sharedassets1.assets.split*` | `HotDog_Cloth_AO` | Texture2D 64x64 ETC_RGB4 | 2 852 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `sunburstBand` | Texture2D 64x64 Alpha8 | 4 200 | efekt lub element interfejsu |
| `sharedassets1.assets.split*` | `PyramidRectangle_Right` | Texture2D 517x182 RGBA32 | 376 492 | efekt lub element interfejsu |
| `sharedassets1.assets.split*` | `MountaineerMask` | Texture2D 512x512 ETC2_RGBA8 | 262 252 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Mountaineer_Props_Albedo` | Texture2D 512x512 ETC2_RGBA8 | 349 668 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Freeze3` | Texture2D 1024x512 ETC2_RGBA8 | 524 388 | Power Play: lód |
| `sharedassets1.assets.split*` | `Scientist_Coat_Spec` | Texture2D 512x512 ETC_RGB4 | 174 888 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Hair_Tiled_Albedo` | Texture2D 512x512 ETC2_RGBA8 | 262 256 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `AnimagicAtlas` | Texture2D 2048x2048 Alpha8 | 4 194 412 | atlas interfejsu |
| `sharedassets1.assets.split*` | `PrincessMask` | Texture2D 512x512 Alpha8 | 262 248 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Glitter_Combo4` | Texture2D 1024x1024 RGBA32 | 4 194 412 | efekt lub element interfejsu |
| `sharedassets1.assets.split*` | `Wizard_Glitter_Particle` | Texture2D 128x128 ETC2_RGBA8 | 16 500 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `PhotoMaskLose` | Texture2D 512x512 ETC2_RGBA8 | 349 660 | zdjęcie końcowe |
| `sharedassets1.assets.split*` | `Mountaineer_Snow_Particle` | Texture2D 128x128 ETC2_RGBA8 | 21 992 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Spaceman_Props_Albedo` | Texture2D 512x512 ETC_RGB4 | 174 892 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `LUT_Scientist` | Texture2D 1024x32 RGB24 | 98 412 | korekcja kolorów |
| `sharedassets1.assets.split*` | `Shared_WhiteSpec` | Texture2D 16x16 RGB24 | 876 | efekt lub element interfejsu |
| `sharedassets1.assets.split*` | `LUT_Lover` | Texture2D 1024x32 RGB24 | 98 408 | korekcja kolorów |
| `sharedassets1.assets.split*` | `Mountaineer_SnowCircleSettled` | Texture2D 512x256 ETC2_RGBA8 | 131 196 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `VignetteMask` | Texture2D 128x128 RGBA32 | 65 640 | efekt lub element interfejsu |
| `sharedassets1.assets.split*` | `(bez nazwy)` | Shader  | 127 072 | shader |
| `sharedassets1.assets.split*` | `(bez nazwy)` | Shader  | 6 176 | shader |
| `sharedassets1.assets.split*` | `(bez nazwy)` | Shader  | 4 156 | shader |
| `sharedassets1.assets.split*` | `(bez nazwy)` | Shader  | 3 560 | shader |
| `sharedassets1.assets.split*` | `(bez nazwy)` | Shader  | 4 420 | shader |
| `sharedassets1.assets.split*` | `(bez nazwy)` | Shader  | 3 632 | shader |
| `sharedassets1.assets.split*` | `(bez nazwy)` | Shader  | 4 268 | shader |
| `sharedassets1.assets.split*` | `killQuestions_en` | TextAsset 0 B | 24 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `killQuestions_ru` | TextAsset 0 B | 24 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `killQuestions_pt-BR` | TextAsset 0 B | 28 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `KIP_App_QuestionText` | TextAsset 26171 B | 26 200 | baza pytań Pass & Play (TSV) |
| `sharedassets1.assets.split*` | `killQuestions_es-MX` | TextAsset 0 B | 28 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `killQuestions_tr` | TextAsset 0 B | 24 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `killQuestions_nl` | TextAsset 0 B | 24 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `KIP_Fact_Text` | TextAsset 2236 B | 2 260 | baza ciekawostek (TSV) |
| `sharedassets1.assets.split*` | `killQuestions_no` | TextAsset 0 B | 24 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `killQuestions_en-US` | TextAsset 0 B | 28 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `FullGameSetup` | TextAsset 1953 B | 1 980 | konfiguracja serwera testowego |
| `sharedassets1.assets.split*` | `killQuestions_fi` | TextAsset 0 B | 24 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `killQuestions_da` | TextAsset 0 B | 24 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `bundleVersion` | TextAsset 5 B | 32 | numer wersji |
| `sharedassets1.assets.split*` | `automationStandaloneServerSetup` | TextAsset 1566 B | 1 608 | konfiguracja serwera testowego |
| `sharedassets1.assets.split*` | `FinaleGameSetup` | TextAsset 999 B | 1 024 | konfiguracja serwera testowego |
| `sharedassets1.assets.split*` | `BackgroundData` | TextAsset 370 B | 396 | definicje teł (JSON) |
| `sharedassets1.assets.split*` | `killQuestions_pt` | TextAsset 0 B | 24 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `killQuestions_de` | TextAsset 0 B | 24 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `killQuestions_fr-CA` | TextAsset 0 B | 28 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `killQuestions_Independent` | TextAsset 10 B | 48 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `killQuestions_es` | TextAsset 0 B | 24 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `SortingGameSetup` | TextAsset 806 B | 832 | konfiguracja serwera testowego |
| `sharedassets1.assets.split*` | `stateVersion` | TextAsset 7 B | 28 | numer wersji |
| `sharedassets1.assets.split*` | `killQuestions_it` | TextAsset 0 B | 24 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `killQuestions_sv` | TextAsset 0 B | 24 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `killQuestions_fr` | TextAsset 0 B | 24 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `killQuestions_pl` | TextAsset 0 B | 24 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `killQuestions_DBG_KEYS` | TextAsset 0 B | 32 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `TriviaGameSetup` | TextAsset 733 B | 760 | konfiguracja serwera testowego |
| `sharedassets1.assets.split*` | `ps4AppName` | TextAsset 535 B | 556 | nazwy gry rozpoznawane na PS4 |
| `sharedassets1.assets.split*` | `killQuestions_DBG_LONG_SINGLE` | TextAsset 0 B | 40 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `killQuestions_DBG_ES` | TextAsset 0 B | 28 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `killQuestions_DBG_LONG_WORDS` | TextAsset 0 B | 36 | identyfikatory wyłączonych pytań |
| `sharedassets1.assets.split*` | `LinkingGameSetup` | TextAsset 806 B | 832 | konfiguracja serwera testowego |
| `sharedassets1.assets.split*` | `Cowgirl_CameraVignetteAnim` | AnimationClip  | 2 428 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `ExpressionsCycle` | AnimationClip  | 13 608 | animacja |
| `sharedassets1.assets.split*` | `HotDog_BG_Idle` | AnimationClip  | 5 968 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Scientist_AtomPaths` | AnimationClip  | 29 596 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Spaceman_Star_Idle` | AnimationClip  | 3 512 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `Spaceman_BG_Idle` | AnimationClip  | 8 960 | rekwizyt lub tło AR postaci |
| `sharedassets1.assets.split*` | `FedraSansArabicAR+LT-Medium` | Font  | 76 433 | czcionka |
