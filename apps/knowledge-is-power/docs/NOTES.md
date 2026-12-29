# Inwentaryzacja: input/app.apk

Data: 2026-12-29. Analiza wyłącznie statyczna, aplikacja nie była uruchamiana.

## Podsumowanie

- Gra Unity **2017.4.35f1** ze skryptami **IL2CPP** (C# skompilowany do kodu natywnego).
- Warstwa androidowa to **Java**; śladów Kotlina nie znaleziono.
- Biblioteki natywne: **arm64-v8a** i **armeabi-v7a**, po 5 plików `.so`. Brak x86/x86_64.
- Kod C# gry jest w `libil2cpp.so` + `global-metadata.dat`, a nie w `classes.dex`.

## Identyfikacja

| Pole | Wartość |
|---|---|
| Pakiet | `com.playstation.knowledge` |
| Nazwa (`app_name`) | Knowledge |
| Wersja | 1.5 (versionCode 10508) ¹ |
| minSdk / targetSdk / compileSdk | 21 ¹ / 30 ¹ / 30 |
| Rozmiar | 103 614 063 B |
| SHA-256 | `b8382fe09858b5eabf953322ecefd0485db67c15c8e283ef083b89fc0e15892d` |
| Schematy podpisu | v1, v2, v3 (jeden certyfikat; v2 zweryfikowany kryptograficznie przez `byo-apk/apkverify.py`) |
| SHA-256 certyfikatu | `e40eef2863aed5965284184a06de06f7117f4b80452ce3ad0e79423d2b8a1e16` |

¹ Z istniejącego wcześniej `tmp_apktool/apktool.yml`.

## Rozpakowanie

`extracted/` zawiera 668 plików (283 750 755 B), bez błędów integralności.
To surowa zawartość ZIP: `extracted/AndroidManifest.xml` jest w **binarnym** AXML.
Czytelna wersja: `tmp_apktool/AndroidManifest.xml` (katalog istniał przed tą analizą; treść odpowiada manifestowi zdekodowanemu przez REA).

## Język i kod

- Jeden plik `classes.dex` (1 890 504 B, DEX 035).
- Kotlin: 0 odwołań do `Lkotlin/` i `Lkotlinx/`, 0 nazw plików `.kt`; 661 różnych nazw `.java`.
- IL2CPP: `libil2cpp.so` oraz `global-metadata.dat` (magic `FAB11BAF`, wersja 24).

Główne pakiety w DEX (role wnioskowane z nazw):

| Pakiet | Prawdopodobna rola |
|---|---|
| `com.playstation.knowledge` | główna aktywność, udostępnianie |
| `com.playstation.companionutil` | wykrywanie PS4 i sesja z konsolą |
| `com.sony.snei` | biblioteka Sony |
| `com.wishstudios.iwyksigparty` | prośby o uprawnienia |
| `com.olokobayusuf.*`, `com.yusufolokoba.*` | NatCam / NatRender (kamera) |
| `com.unity3d.player`, `bitter.jnibridge`, `org.fmod` | środowisko Unity, dźwięk |
| `android.support.v4`, `v13` | biblioteki wsparcia Android |

## Biblioteki natywne

Architektury potwierdzone w nagłówkach ELF (AArch64 64-bit, ARM 32-bit). Rozmiary w bajtach.

| Plik | arm64-v8a | armeabi-v7a | Rola |
|---|---:|---:|---|
| `libil2cpp.so` | 25 790 624 | 20 456 340 | kod C# gry |
| `libunity.so` | 14 379 192 | 13 574 068 | silnik Unity |
| `libdlibfacelandmarkdetector.so` | 2 213 800 | 1 758 664 | punkty twarzy (dlib) |
| `libNatRender.so` | 5 912 | 13 996 | renderowanie obrazu kamery |
| `libmain.so` | 7 064 | 18 024 | loader Unity |

## Uprawnienia

Wszystkie z prefiksem `android.permission.`:

- `INTERNET`
- `ACCESS_NETWORK_STATE`
- `CHANGE_NETWORK_STATE`
- `ACCESS_WIFI_STATE`
- `WAKE_LOCK`
- `CAMERA`
- `FLASHLIGHT`
- `READ_EXTERNAL_STORAGE` (zadeklarowane dwa razy)
- `WRITE_EXTERNAL_STORAGE`

Kamera (także przednia, autofocus, camera2) i ekran dotykowy mają `required="false"`. Wymagane OpenGL ES 2.0.

## Aktywności

„Domyślnie” = brak atrybutu `android:exported`; przy targetSdk 30 decyduje obecność `intent-filter`.

| Aktywność | Eksportowana | Uwagi |
|---|---|---|
| `com.playstation.knowledge.UnityPlayerActivityWithPS4Discovery` | tak (domyślnie) | **startowa**: LAUNCHER + LEANBACK_LAUNCHER, `singleTask`, `sensorLandscape`; deep link `knowledge://mainmenu` |
| `com.wishstudios.iwyksigparty.androidpermissions.PermissionRequestActivity` | tak (domyślnie) | akcja `com.wishstudios.iwyksigparty.androidaermissions.ANDROID_PERMISSIONS_ACTIVITY` (literówka „aermissions” jest w oryginale) |
| `com.playstation.knowledge.socialshareplugin.SocialShareActivity` | tak (domyślnie) | akcja `com.playstation.knowledge.socialshareplugin.SOCIAL_SHARE_ACTIVITY` |
| `com.playstation.companionutil.CompanionUtilDummyActivity` | nie | |
| `com.playstation.companionutil.CompanionUtilDiscoveryActivity` | nie | |
| `com.yusufolokoba.natcam.com.olokobayusuf.natcam.CameraDevice$PermissionsActivity` | nie (domyślnie) | |

Pozostałe komponenty:

- Usługa `com.playstation.companionutil.CompanionUtilSessionService` (nieeksportowana).
- Provider `android.support.v4.content.FileProvider`, authority `com.playstation.knowledge.socialshareplugin.sharefileprovider` (nieeksportowany, `grantUriPermissions=true`).
- Brak receiverów.

## Assety

Główna lokalizacja: `extracted/assets/` (ok. 195 MiB).

| Ścieżka w `extracted/` | Zawartość |
|---|---|
| `assets/bin/Data/` | dane Unity (ok. 158 MiB) |
| `assets/bin/Data/level0`, `level1.split0-3` | sceny |
| `assets/bin/Data/sharedassets0.assets.split0-1`, `sharedassets1.assets.split0-68` | assety scen, pocięte na części po 1 MiB |
| `assets/bin/Data/<32 znaki hex>` | 437 plików z assetami Unity |
| `assets/bin/Data/*.resource` | 103 pliki z dźwiękiem Vorbis 48 kHz (kontener FSB Unity) |
| `assets/bin/Data/globalgamemanagers*`, `Resources/`, `unity default resources` | ustawienia i zasoby wbudowane |
| `assets/bin/Data/Managed/Metadata/global-metadata.dat` | metadane IL2CPP (6 433 136 B) |
| `assets/bin/Data/Managed/SymbolMap-ARM64`, `SymbolMap-ARMv7` | tablice (adres, rozmiar) funkcji `libil2cpp.so`, bez nazw |
| `assets/FaceDetectionData/` | kaskady XML i modele punktów twarzy (przód/lewo/prawo) |
| `assets/sp_human_face_68_for_mobile.dat` | 68-punktowy model twarzy (25 034 631 B) |
| `res/` | tylko ikony, baner, splash i `xml/file_provider_paths.xml` |

Pliki `.splitN` trzeba skleić w kolejności **numerycznej** (0, 1, 2, … 10), zanim otworzy się je w narzędziu, które nie robi tego samo.

## Ograniczenia

- `inspect_android_package` w REA nie zadziałało: brak `REA_JADX_MCP_JAR`. Manifest zdekodowano przez `decode_android_resources` (apktool), a język ustalono, przeszukując `classes.dex`.
- W pierwszym etapie kodu C# nie dekompilowano. Funkcje potrzebne portowi zdekompilowano później w Ghidrze; wyniki są w sekcji „Logika odtworzona z dekompilacji”.

## Dowody REA

- Rozpakowanie: `ev_c6b87880e47c9bf2f5a2142aa2e73d6f22678f3b0b5ef833bac52d19e4ae654b`
- Manifest i zasoby: `ev_ccf9190a32e45939ee635ac6875bf0a31c4bde7c1a221437dbd7b8d845704dbd`
- Podpis: `ev_f8c0af342d236d4c59538707be60e8db397cf73e1ca16acc82b647a06533cef4`

Identyfikatory dotyczą bieżącej sesji REA; dowodów nie wyeksportowano do pliku.

---

# Analiza pod port

## Metoda i pewność

- Klasy, pola, enumy i literały odczytano z `global-metadata.dat`. `inspect_il2cpp_metadata` z REA odrzuciło ten wariant wersji 24 (nagłówek 272 B zamiast 264 B), więc użyto własnego parsera tylko do odczytu.
- Przejścia i wywołania odczytano z kodu ARM64: bezpośrednie skoki `BL` wraz ze stałymi argumentami. Wywołania wirtualne i przez delegaty nie są widoczne, więc listy przejść mogą być niepełne. Warunki przejść w grze z PS4 ustalono później dekompilacją (patrz „Logika odtworzona z dekompilacji”).
- Klasy C# nie mają ścieżek plików źródłowych; wszystkie są w `Assembly-CSharp.dll`, skompilowanym do `lib/*/libil2cpp.so`.
- Klasy Java: `tmp_jadx/sources/` (katalog istniał przed tą analizą).
- Nic nie uruchamiano. Oznaczenie **(wniosek)** = interpretacja, a nie odczyt.

## Architektura

Przepływ jednokierunkowy, podobny do Reduksa:

```
Worker / widok -> InputEventArgs -> InputHandler -> Request -> RequestProcessor -> Controller -> State -> GuiView
```

| Element | Klasa |
|---|---|
| Magistrala | `EventProcessorSystem`, `InputHandlerSystem`, `RequestProcessorSystem` |
| Korzeń stanu | `StateManager` -> `AppState` (`GuiState`, `PartySessionState`, `PassPlaySessionState`, `CameraState`, `SoundState`) |
| Zegar | `TickWorker` -> `TickInputHandler` -> `TickMonitorManager` |
| Ekrany i nakładki | `GuiScreenSystemController`, `GuiOverlaySystemController`, `GuiScreenStateFactory` |

Sceny Unity: `App-Loading.unity` (`level0`) i `App-Master.unity` (`level1`). Wszystkie ekrany są w drugiej scenie; zmienia się tylko `eGuiScreenType`.

## Mapa ekranów

Konwencja nazw: `<Nazwa>ScreenState`, `<Nazwa>ScreenView`, `<Nazwa>ScreenInputHandler`.

| ID | `eGuiScreenType` | Klasa widoku | Rola |
|---:|---|---|---|
| 60 | STARTUP | `StartupScreenView` | start |
| 1 | INITIAL | `MainMenuScreenView` | menu główne |
| 46 | CHOOSE_PS4 | `ChoosePS4ScreenView` | wybór konsoli |
| 45 | MANUAL_IP_ENTRY | `ManualIpEntryScreenView` | ręczny adres IP |
| 41 | CONNECTION_HELP | `ConnectionHelpScreenView` | pomoc z połączeniem |
| 62 | WIFI_DIRECT | `WifiDirectScreenView` | hotspot PS4 |
| 3 | JOINED_GAME | `JoinedGameScreenView` | dołączono |
| 4 | NAME_ENTRY | `NameEntryScreenView` | imię |
| 18 | PROFILE_AVATAR_PORTRAIT | `ProfileAvatarPortraitScreenView` | postać i zdjęcie |
| 15 | CONFIRM_PROFILE | `ConfirmProfileScreenView` | zatwierdzenie profilu |
| 30 | GENERAL_HOLDING | `GeneralHoldingScreenView` | oczekiwanie |
| 33 | LOOK_AT_TV_HOLDING | `LookAtTvHoldingScreenView` | „patrz na TV” |
| 40 | PARTY_CONTINUE | `PartyContinueScreenView` | kontynuuj / start |
| 9 | CATEGORY_SELECT | `CategorySelectScreenView` | wybór kategorii (drzwi) |
| 19 | OVERRULE | `OverruleScreenView` | przejęcie wyboru kategorii |
| 10 | POWER_PLAY_SELECT | `PowerPlaySelectScreenView` | wybór Power Play i celu |
| 8 | TRIVIA_ANSWER | `TriviaAnswerScreenView` | pytanie z 4 odpowiedziami |
| 20 | GUESSTIMATE | `GuesstimateScreenView` | szacowanie suwakiem |
| 21 | SORTING | `SortingScreenView` | sortowanie do 2 koszyków |
| 22 | LINKING | `LinkingScreenView` | łączenie par |
| 401 | PASS_PLAY_INITIAL | `PassPlayInitialScreenView` | wstęp Pass & Play |
| 402 | PASS_PLAY_TEAM_SELECT | `PassPlayTeamSelectScreenView` | wybór postaci drużyn |
| 403 | PASS_PLAY_TEAM_READY | `PassPlayTeamReadyScreenView` | drużyna gotowa |
| 404 | PASS_PLAY_QUESTION_PREVIEW | `PassPlayQuestionPreviewScreenView` | podgląd pytania |
| 405 | PASS_PLAY_CHOOSE_POWERPLAY | `PassPlayChoosePowerplayScreenView` | Power Play dla rywala |
| 406 | PASS_PLAY_PASS | `PassPlayPassScreenView` | przekaż urządzenie |
| 407 | PASS_PLAY_REVEAL_COUNTDOWN | `PassPlayRevealCountdownScreenView` | odliczanie do wyników |
| 408 | PASS_PLAY_RESULTS | `PassPlayResultsScreenView` | wyniki |
| 409 | PASS_PLAY_FINAL_PHOTO | `PassPlayFinalPhotoScreenView` | zdjęcia zwycięzcy i przegranego |
| 410 | PASS_PLAY_SHARE | `PassPlayShareScreenView` | udostępnianie |
| 56 | LEGAL_INFO | `LegalInfoScreenView` | informacje prawne |
| 55 | MARKETING | `MarketingScreenView` | marketing; brak znalezionego wejścia |
| 9999 | LOADING | `LoadingScreenView` | ładowanie |
| 13, 100, 300, 900 | DEBUG_SERVER_SETUP, FACE_DETECTION_TEST, AR_EFFECTS, GAMEPLAY_PROTOTYPE | m.in. `DebugServerSetupScreenView`, `ArEffectsScreenView` | testowe **(wniosek)** |

Nakładki (`eGuiOverlayType`): NAVIGATION_BAR 2, SMALL_CAMERA 10, PARTY_GAME_PLAYER_COLOR 16, PARTY_GAME_FACT 20, CONNECTION_WARNING 25, UNARY_POPUP 29, BINARY_POPUP 30, PAUSE 35, OPTIONS 37, PARTY_GAME_CONNECTION_STATUS 50, INTRO_SLIDES 95, DISCONNECTED_POPUP 96, TUTORIAL_HINTS 97, WIFI_CONNECTIVITY 101, PASS_PLAY_PROGRESS 400 oraz testowe 90, 91, 92, 200.

### Przejścia

**Start i menu**

| Z | Do | Gdzie w kodzie |
|---|---|---|
| (start) | STARTUP | `StateManager::SetAppState`, `SetAppTelemetryState` (może też otworzyć INTRO_SLIDES) |
| STARTUP | INITIAL | `StartupScreenInputHandler` |
| INITIAL | CHOOSE_PS4, PASS_PLAY_INITIAL, ekrany testowe | `MainMenuScreenInputHandler` |
| CHOOSE_PS4 | INITIAL | `ChoosePS4ScreenInputHandler` |
| CONNECTION_HELP | WIFI_DIRECT, MANUAL_IP_ENTRY | `ConnectionHelpScreenInputHandler` |
| nakładka OPTIONS | CONNECTION_HELP, LEGAL_INFO, STARTUP, INTRO_SLIDES | `OptionsOverlayInputHandler` |

**Pass & Play (offline)**

```
INITIAL -> PASS_PLAY_INITIAL -> TEAM_SELECT -> TEAM_READY -> QUESTION_PREVIEW -> TRIVIA_ANSWER -> CHOOSE_POWERPLAY
CHOOSE_POWERPLAY -> PASS -> TEAM_READY              (kolejny gracz lub runda)
CHOOSE_POWERPLAY -> REVEAL_COUNTDOWN -> RESULTS -> FINAL_PHOTO -> SHARE
RESULTS -> TEAM_SELECT | INITIAL                    SHARE -> TEAM_SELECT | INITIAL
```

Kod: `PassPlay*ScreenInputHandler`, `PassPlayGameTickMonitor::Run*`, `TriviaAnswerScreenInputHandler`, `PartyGameQuestionActivityTimeoutRequest`.

**Gra z PS4 (steruje konsola)**

```
JOINED_GAME -> NAME_ENTRY / PROFILE_AVATAR_PORTRAIT / CONFIRM_PROFILE -> GENERAL_HOLDING
komunikat z PS4 -> CATEGORY_SELECT | OVERRULE | POWER_PLAY_SELECT | TRIVIA_ANSWER | GUESSTIMATE | SORTING | LINKING | PARTY_CONTINUE
odpowiedź lub koniec czasu -> LOOK_AT_TV_HOLDING -> następny komunikat
rozłączenie -> INITIAL (+ DISCONNECTED_POPUP lub UNARY_POPUP)
```

Kod: `ConsoleConnectivityInputHandler::HandleEvent` (osobne przeciążenie na każdy komunikat), `ProfileFlowHelper`, `PartyGameProfileCreationChangeStepRequest`.

## Maszyna stanów

| Poziom | Enum | Wartości |
|---|---|---|
| Połączenie | `eConnectionStatus` | INVALID -1, NOT_TRYING 0, FAILED 1, TRYING_TO_CONNECT 2, CONNECTED 3, DISCONNECTING 4, REJECT_CONNECTION 5 |
| Szukanie konsoli | `eServerObservanceState` | SEARCHING 0, NOT_SEARCHING 1, ATTEMPTING_WIFI_DIRECT_CONNECTION 2, AWAITING_RESULTS_OF_WIFI_DIRECT 3, CONNECTING 4 |
| Sesja z PS4 | `ePartySessionStage` | ESTABLISHING_CONNECTION 1, IN_GAME 2, WAIT_AFTER_GAME_FINISH 3 |
| Gra z PS4 | `ePartyGameStage` | SETUP 1, PLAYING 2 |
| Przygotowanie | `ePartyGameSetupStage` | WAIT_AFTER_JOINING 1, CREATING_PROFILE 2, WAIT_TO_SUBMIT_PROFILE 3, PROMPTING_START 4, PROFILE_SUBMITTED 5 |
| Profil | `ePartyProfileCreationStage` | ENTERING_NAME 3, COMPLETE 4, CHARACTER_SELECT_TAKING_PHOTO 5 |
| Awatar | `ePartyAvatarSelectionStage` | NOT_CHOSEN 1, REQUESTING_LOCK 2, CHOICE_LOCKED 3, CHOICE_CONFIRMED 4 |
| Rozgrywka z PS4 | `ePartyGamePlayingStage` | IN_ACTIVITY 1, PROMPTING_TO_CONTINUE 2, HOLDING_BETWEEN_ACTIVITIES 3 |
| Aktywność | `ePartyActivityType` | TRIVIA_QUESTION 10, GUESS_QUESTION 20, SORT_QUESTION 30, LINK_QUESTION 50, DEPLOY_ABILITY 100, SELECT_CATEGORY 200, OVERRULE 300 |
| Sesja Pass & Play | `ePassPlaySessionStage` | PRE_GAME_INTRO 1, PRE_GAME_TEAM_SELECT 2, IN_GAME 3, POST_GAME_REVEAL_COUNTDOWN 4, POST_GAME_RESULTS 5, POST_GAME_PHOTO 6 |
| Rozgrywka Pass & Play | `ePassPlayGamePlayingStage` | WAITING_FOR_PLAYER 1, VIEWING_QUESTION 2, ANSWERING_QUESTION 3, CHOOSING_POWERPLAY 4, PROMPTING_TO_PASS 5, FINAL_PHOTO 6 |

Stałe Pass & Play (`PassPlayGameConstants`): 2 graczy, 5 rund, 1 punkt za wygraną, 4 Power Play na grę; podgląd pytania 7 s, odpowiedź 30 s, przekazanie 1,6 s, odliczanie wyników 5 s, przytrzymanie startu 2 s.

Power Play (`PowerType`): Bet 1, Duel 2, Buddyup 3, Freeze 4, Bomb 5, Overload 6, Paint 7, Flashpoints 8, Mask 9, Gloop_Freeze 10, Freeze_Bomb 11, Gloop_Nibblers 12.

## Formaty zapisu danych

`<pdp>` = `Application.persistentDataPath`.

### Pliki

| Ścieżka | Format | Zawartość | Klasa |
|---|---|---|---|
| `<pdp>/KipPermissions.json` | JSON (Newtonsoft) | `PermissionsState`: `permissions[]` (`type`, `state`), `numTimesSeenAppPopup` | `AppSerializationLeftovers` |
| `<pdp>/KIPTelemetry.json` | JSON (Newtonsoft) | `AppTelemetryState`: m.in. `haveSeenIntro`, `isAudioMuted`, `numTimesPlayedPassPlay`, `gameStartTime` | `AppTelemetryStateSerialiser` |
| `<pdp>/PassPlay/QuestionBurnData.txt` | JSON (`JsonUtility`) mimo `.txt` | `burnedQuestions[]` (`questionId`, `burn`), `highestBurn`: użyte pytania | `PassPlayQuestionBurnData` |
| `<pdp>/<nazwa>.jpg`, `.png`, `.raw`, `<nazwa>_THUMBNAIL.*` | JPEG / PNG / surowe piksele | obrazy robocze, m.in. portrety **(wniosek)** | `DebugTextureOnDiskProvider` |
| `<pdp>/DebugServerSetup/debugServerSetup.json`, `<pdp>/LOGS/*.logFile`, `<pdp>/AutomatedTest-*` | JSON / tekst | testowe | `DebugServerSetupJsonSaveAndLoad`, `LogFileStream`, `AutomatedTestResults` |
| `getExternalCacheDir()` | obraz | zdjęcie do udostępnienia | Java `SocialShareActivity` |

Mimo nazwy `KIPTelemetry.json` przechowuje też ustawienia (wyciszenie, obejrzany wstęp), więc port musi go zastąpić.

### PlayerPrefs

| Klucz | Zawartość | Klasa |
|---|---|---|
| `SESSION_ID`, `OLD_SERVER_IP`, `OLD_SERVER_NAME`, `OLD_PLAYER_ID`, `OLD_PORTRAIT_ID`, `OLD_NAME`, `OLD_AVATAR`, `OLD_COLOUR` (z sufiksami `R`, `G`, `B`) | powrót do przerwanej gry; możliwy prefiks z `get_Prefix` | `DebugGameDataSaveAndLoad` (nazwa „Debug”, ale używa jej `ConsoleConnectivityController::Connect`) |
| `DEBUG_PARTY_SERVER_IP` | ostatni adres IP | `DebugConsoleConnectivityState` |
| `ANDROID_PERMISSIONS_PLAYER_PREFS_<uprawnienie>` | czy już pytano | `DevicePermissionsPluginAndroid` |
| `KIP_PRIVACY_API_USERNAME`, `KIP_PRIVACY_API_PASSWORD` | zaszyfrowane dane API prywatności | `PrivacyApi.AppPrivacyPermissionApiHelper` |
| `KIP2_Credentials_Encryption_Key`, `KIP2_Credentials_IV_Key` | klucz i IV AES w Base64 | `PrivacyApi.Credentials` |

Klucz AES leży obok zaszyfrowanych danych, więc nie daje realnej ochrony. W porcie lepiej użyć systemowego magazynu kluczy.

### Formaty danych wejściowych

| Dane | Format |
|---|---|
| `localisation/apptext_*.loc` | TSV, nagłówek `String Id<TAB>Localised Text`; `{n}` = nowa linia |
| `KIP_App_QuestionText` | TSV: id, id tekstu, 4 id odpowiedzi, kategorie; ok. 217 pytań |
| `KIP_Fact_Text` | TSV: id, id tekstu, kategoria |
| `audio/sounddata`, `buttonprofiles`, `*.gut`, `*.guq` | JSON Newtonsoft z `$type` (nazwa klasy C#) |

W `KIP_App_QuestionText` nie ma osobnej kolumny poprawnej odpowiedzi. Poprawna jest odpowiedź z sufiksem `_Answer1`: ten identyfikator buduje `DisplayTextHelper::GeneratePassPlayCorrectAnswerStringId`, wywoływane w `PassPlayQuestionData::GetInGameData`. Kolejność miesza `PassPlayQuestionDataInGame::ShuffleAnswers`, więc port nie może pokazywać odpowiedzi w kolejności z pliku.

## Zależności sieciowe

### PS4 w sieci lokalnej

| Warstwa | Szczegóły | Klasa |
|---|---|---|
| Wykrywanie | UDP 987, `SRCH * HTTP/1.1`, `device-discovery-protocol-version:00020020` | Java `companionutil/CompanionUtilDiscovery.java`; C# `PS4Discovery`; most `UnityPlayerActivityWithPS4Discovery` |
| Wybudzanie / start | UDP 987, `LAUNCH * HTTP/1.1` i pakiet wybudzenia | Java `companionutil/g.java`, `CompanionUtilWakeup.java` |
| Sesja Companion | TCP, AES-CBC i RSA-OAEP; port nieustalony, użycie w grze niepotwierdzone | Java `companionutil/w.java`, `b.java`, `c.java`, `p.java` |
| Transport gry | UDP: aplikacja wysyła na port **9066**, a słucha na **9060**; do obu dochodzi `portOffset` | `ConsoleConnector`, `ClientUDPCommsProvider`, `ClientUDPDataComms`, `NetworkConfig` |
| Dane gry | JSON w pakietach UDP z potwierdzeniami | `JSONSocketSend`, `JSONSocketReceive`, `JSONReceive`, `JSONMessage` |

- Połączenie zaczyna pakiet „join magic” z identyfikatorem urządzenia; odmowa to `RefuseReason`: NotAllowed 1, NoFreeSlots 2, OnlyOneAllowed 3, HotSpotEstablished 4.
- Bufor UDP 1024 B; heartbeat co 1 s; zerwanie po 17 s; duże transfery od 131 062 B, do 262 144 B, w częściach po 65 526 B.
- Ramki: `UDPPart`, `UDPBatch`, `UDPAcknowledgement`, `Wish.Core.UDPBigTransferHeader`.
- `UNETClient::Connect` to pusta funkcja (samo `ret`), więc Unity UNET nie jest tu transportem.

Komunikaty (`KnowledgeIsPower.*`):

| Faza | Z PS4 | Do PS4 |
|---|---|---|
| Kategoria | `ServerCategorySelectChoices`, `ServerRequestCategorySelectChoice` | `ClientCategorySelectChoice` |
| Przejęcie | `ServerBeginCategorySelectOverride`, `ServerCategorySelectOverrideSuccess` | `ClientCategorySelectOverride` |
| Power Play | `ServerBeginPowerPlayPhase`, `ServerRequestPowerPlayChoice` | `ClientPowerPlayChoice`, `ClientBombsDetonated` |
| Trivia | `ServerBeginTriviaAnsweringPhase` | `ClientTriviaAnswer` |
| Szacowanie | `ServerBeginGuesstimateAnsweringPhase` | `ClientGuesstimateAnswer` |
| Sortowanie | `ServerBeginSortingAnsweringPhase` | `ClientSortingAnswer` |
| Łączenie | `ServerBeginLinkingAnsweringPhase` | `ClientLinkingAnswer` |
| Awatar | `ServerAvatarStatusMessage`, `ServerAvatarRequestResponseMessage` | `ClientRequestAvatarMessage`, `ClientConfirmAvatarMessage` |

Sesja i obrazy: `AssignPlayerIDAndSlotMessage`, `ClientQuizCommandMessage`, `ClientHoldingScreenCommandMessage`, `ClientPlayerProfileMessage`, `ImageContentTransferMessage`, `ResourceRequirementsMessage`.

### Internet

| Usługa | Adres | Klasa |
|---|---|---|
| Telemetria | `https://kip.api.wwsga.me/games/<id>/telemetry` (oraz wersja `dev`); POST, gzip, podpis HMAC-SHA1 | `TelemetrySender`, `ProjectTelemetryConfig` |
| Zgody prywatności | `https://app-perms.playstation.com` (`create`, `token`, `status`), HTTP Basic | `PrivacyApi.*` |
| Strony prawne | `https://www.playstation.com/legal/` i `/legal/privacy-policy/` | `LegalInfoScreenInputHandler` |
| Logowanie PSN i API społeczności | `auth.api.*sonyentertainmentnetwork.com`, `*.playstation.net` | Java `com/sony/snei/**`, `companionutil/web/**`; użycie w grze niepotwierdzone |

Czy te serwery nadal działają, nie sprawdzano. W APK są wbudowane sekrety klienta (`PS4Discovery`, `ProjectTelemetryConfig`); ich wartości celowo tu pominięto i nie należy ich przenosić do portu.

### Biblioteki i API systemu

| Zależność | Użycie |
|---|---|
| dlib (`libdlibfacelandmarkdetector.so`) | punkty twarzy |
| NatCam / NatRender | kamera |
| NGUI | cały interfejs |
| Newtonsoft.Json, MiniJSON, `JsonUtility` | serializacja |
| FMOD (w Unity) | dźwięk |
| Java `localwifiipaddressplugin.UnityInterface` | adres IP, SSID |
| Java `androidpermissions.UnityInterface` | uprawnienia |
| Java `socialshareplugin.UnityInterface` | udostępnianie |

## Biblioteki .so: co konkretnie zbadać

Adresy to przesunięcia wirtualne w **arm64-v8a**, rozmiary w bajtach (z `SymbolMap-ARM64`, a dla eksportów z ELF). W `armeabi-v7a` są inne. `libil2cpp.so` nie eksportuje nazw metod C#; pochodzą z metadanych.

### Priorytet 1: `libil2cpp.so`, pętla i logika

| Funkcja | Adres | Rozmiar | Po co |
|---|---|---:|---|
| `TickWorker::Update` | `0x600c78` | 212 | wejście pętli gry co klatkę |
| `TickInputHandler::HandleEvent(TickUpdateEventArgs)` | `0x600224` | 208 | rozdział tyknięcia |
| `TickMonitorManager::RunAll` | `0x600810` | 236 | uruchamia wszystkie monitory |
| `EventProcessorSystem::Awake` | `0x6c6da0` | 2192 | podłączenie całej magistrali |
| `StateManager::SetAppState` | `0x5f50ec` | 1616 | odtwarzanie stanu |
| `GuiScreenRequestProcessor::ProcessRequest(GuiChangeScreenRequest)` | `0x111ade0` | 764 | reguły zmiany ekranu |
| `GuiView::Update` / `RefreshView` | `0x1124d98` / `0x1124eb8` | 164 / 160 | odświeżanie interfejsu |
| `PassPlayGameTickMonitor::Run` | `0x783b68` | 220 | zegar Pass & Play |
| `PassPlayGameTickMonitor::RunPreviewQuestionScreen` | `0x78455c` | 3280 | budowa pytania i Power Play |
| `PassPlayGameController::FinishCurrentRound` | `0x77e8e0` | 1412 | rozstrzyganie rundy |
| `PassPlayGameController::NextPlayer` | `0x77f774` | 856 | zmiana gracza |
| `PassPlayQuestionDataContainer::GetRandomQuestionSelection` | `0x78ac28` | 1520 | losowanie pytań |

### Priorytet 2: `libil2cpp.so`, dekodowanie formatów

| Funkcja | Adres | Rozmiar | Po co |
|---|---|---:|---|
| `LocalisationDataHelper::LoadDataFileIntoCache` | `0x1154aa8` | 776 | parser `.loc` |
| `PassPlayQuestionData::PopulateFromTsvLine` | `0x789d2c` | 752 | znaczenie kolumn pytań |
| `PassPlayQuestionData::GetInGameData` | `0x789b98` | 316 | wyznacza `correctAnswerIndex` |
| `GuesstimateVisualDataHelper::CreateDataFromJson` | `0x753a54` | 488 | szablony `.gut` / `.guq` |
| `SoundDataManager::LoadFile` | `0x6608e8` | 240 | mapa dźwięków |
| `JSONReceive::Initialise` / `HandleJSON(string,double)` | `0x1139478` / `0x1139bc0` | 1524 / 908 | typy i rozdział komunikatów PS4 |
| `ClientUDPCommsProvider::TrySendJoinMagic` | `0x5ac850` | 536 | format powitania |
| `ClientUDPCommsProvider::GetMatchesJoinResponse` | `0x5acb24` | 456 | format odpowiedzi |
| `ClientUDPDataComms::ThreadFunc` | `0x5aaae4` | 1704 | pętla sieciowa |
| `UDPPart::MakePart` / `GetIsPartData` | `0x73a454` / `0x7359a4` | 384 / 668 | nagłówek części |
| `UDPBatch::MakeBatch` / `ParseBatch` | `0x73b3b8` / `0x73b8cc` | 484 / 792 | łączenie pakietów |
| `UDPAcknowledgement::MakeAck` / `ReadAck` | `0x736a9c` / `0x73a9d4` | 332 / 316 | potwierdzenia |
| `Wish.Core.UDPBigTransferHeader::MakeHeader` / `ParseHeader` | `0x102bb98` / `0x102bc28` | 144 / 392 | transfer obrazów |

Funkcje sieciowe są potrzebne tylko wtedy, gdy port ma współpracować z grą na PS4.

### Priorytet 3: `libil2cpp.so`, fizyka i gesty

Nie znaleziono rozgrywki opartej na silniku fizyki Unity: jedyne wykryte bezpośrednie wywołania `Rigidbody` to `set_isKinematic`. „Fizyka” to własna matematyka:

| Funkcja | Adres | Rozmiar | Po co |
|---|---|---:|---|
| `PhysicalWalk.DampedSpringMotionCopier::FacePropsUpdate` | `0x674364` | 560 | krok sprężyny rekwizytów AR |
| `...::ApplyPositionalSpring` / `ApplyRotationalSpring` | `0x672964` / `0x673308` | 1772 / 1572 | sprężyna pozycji i obrotu |
| `...::DampedSpringGeneralSolution(float...)` | `0x673050` | 696 | wzór oscylatora tłumionego |
| `...::DampedSpringGeneralSolution(Quaternion...)` | `0x673a64` | 2292 | wersja obrotowa |
| `GuiScratchPanelView::DoScratchAtUV` | `0x76fc50` | 1276 | ścieranie farby i lodu |
| `GuiScratchPanelDrawingHelper::CalculatePixelAreaContainingPixelStroke` | `0x76dcf8` | 1268 | zasięg pociągnięcia |

### Priorytet 4: `libdlibfacelandmarkdetector.so`, twarz

Zacząć od strony C# w `libil2cpp.so`: `HybridFaceDetectionPlugin::DetectLandmarks` (`0x6d8800`, 788 B), `HybridFaceDetectionPluginNativeInterface::setup` (`0x1128728`, 312 B), `_FaceDetectorGetFace` (`0x1128a00`, 796 B) i `_FaceDetectorGetLandmarks` (`0x1128d1c`, 504 B).

| Eksport | Adres | Rozmiar | Rola |
|---|---|---:|---|
| `DlibFaceLandmarkDetector_LoadShapePredictor` | `0x896ec` | 608 | wczytanie modelu `.dat` |
| `DlibFaceLandmarkDetector_SetImage` | `0x8b168` | 1356 | format obrazu wejściowego |
| `DlibFaceLandmarkDetector_Detect` | `0xac8b8` | 300 | wykrycie twarzy |
| `DlibFaceLandmarkDetector_DetectLandmark` | `0x959ac` | 492 | 68 punktów |
| `DlibFaceLandmarkDetector_GetDetectResult` / `GetDetectLandmarkResult` | `0x81030` / `0x810ec` | 188 / 48 | układ wyników |

Wystarczy poznać układ danych; samego algorytmu nie trzeba odtwarzać, bo dlib jest biblioteką open source. `_FaceDetectorSetDetectionParameters` i `_FaceDetectorDetectFaces*` to puste funkcje, a `setup` używa tylko `sp_human_face_68_for_mobile.dat`. Dlatego `assets/FaceDetectionData/` jest prawdopodobnie zbędne **(wniosek)**.

### Pominąć

| Biblioteka | Powód |
|---|---|
| `libunity.so` | silnik Unity; eksportuje tylko `JNI_OnLoad`, `JNI_OnUnload`, `UnitySendMessage` |
| `libmain.so` | loader; tylko `JNI_OnLoad` |
| `libNatRender.so` | dwie małe funkcje: `Java_com_olokobayusuf_natrender_Unmanaged_copyFrame` (`0x68c`, 148 B) i `..._baseAddress` (`0x720`, 16 B) |

## Wymagane assety

Pełna lista (ścieżka w APK, format, rozmiar, rola, czy potrzebny) jest w **[ASSETS.md](ASSETS.md)**. Skrót grup z `assets/bin/Data/`:

| Grupa (`Resources`) | Liczba | Format | Rozmiar (B) | Rola |
|---|---:|---|---:|---|
| `audio/sounds/**` (bez testowych) | 99 | Vorbis 48 kHz | 2 579 752 | efekty dźwiękowe |
| `audio/sounddata` | 1 | JSON | 22 612 | mapa zdarzeń na dźwięki |
| `controlledimages/avatars` | 40 | ETC2 256x512 | 6 111 068 | 8 postaci w 5 wariantach |
| `controlledimages/doors` | 20 | ETC2 | 4 016 160 | drzwi kategorii |
| `controlledimages/introslides` | 10 | ETC/ETC2 | 7 382 032 | wstęp |
| `controlledimages/scroll`, `rainbow` | 5 | ETC2 | 1 102 344 | ciekawostki, tło finału |
| `localisation` (bez testowych) | 24 | TSV | 1 737 944 | teksty; w tym jeden pusty znacznik |
| `localisedlogoimages` | 24 | RGBA32 / ETC2 | 25 896 480 | logo w 12 wersjach |
| `guesstimatevisualdata` | 10 | JSON | 153 920 | szablony szacowania |
| `buttonprofiles` | 1 | JSON | 223 020 | animacje przycisków |
| `shaders/**` | 142 | shadery Unity | 1 601 172 | do napisania od nowa poza Unity |

Do tego:

- `sharedassets1.assets.split0-68` (72 094 012 B): atlasy interfejsu, efekty Power Play, rekwizyty AR, czcionka arabska, baza pytań.
- `sharedassets0.assets.split0-1` (1 238 441 B): czcionki Museo i Caecilia, plansza startowa.
- `assets/sp_human_face_68_for_mobile.dat` (25 034 631 B): tylko dla efektów AR.

Zbędne: `lena`, `cat`, `family`, `benchmark_image_*` (przykłady wtyczki dlib), `apptext_dbg_*`, `debugimages`, `scecompanionutilresorce.bundle`.

Binarnych assetów nie skopiowano. Grafika, dźwięk, czcionki i pytania należą do Sony, Wish Studios lub innych właścicieli, więc publikacja portu z nimi wymaga zgody; bezpieczniej wczytywać je z APK użytkownika.

## Logika odtworzona z dekompilacji

Źródło: Ghidra, `lib/arm64-v8a/libil2cpp.so`, nazwy z `global-metadata.dat`. Implementacja: `port/core/`. Zgodności nie sprawdzono z prawdziwą PS4.

### Pakiety UDP

Liczby to int32 little-endian, `magic` zapisany szesnastkowo.

| Pakiet | Układ |
|---|---|
| Dołączenie (co 1,5 s, limit 10 s) | `0c89e8846103f4`, bajt losowy, długość UID, UID |
| Zgoda / odmowa | `4edd96663b274f`, bajt z prośby / `e558fc895c8df0`, bajt powodu |
| Część (maks. 1024 B) | `ae7f`, id, liczba części, indeks, rozmiar, przesunięcie, dane |
| Potwierdzenie (38 B) | `8a33`, id, 4 × uint64: bit 1 = brakująca część |
| Heartbeat | potwierdzenie z id −1, co 1 s |
| Koperta | `3329`, id transferu, rozmiar, dane |
| Paczka | w danych koperty (z własnym id): `841240ee`, wielokrotnie (rozmiar, id, dane), `3290` |
| Duży transfer | `fa736edfb53bcfe4`, rozmiar, id, dane w kawałkach po 65 526 B |

JSON ma id transferu −7503 i pole `TypeString` z pełną nazwą typu. Brak danych przez 17 s zrywa połączenie; ostrzeżenie pojawia się, gdy do zerwania zostaje mniej niż 11,322 s.

### Sesja

1. `InterfaceVersionMessage` musi mieć wartość `KIP_2016-11-14-1222`; inaczej aplikacja się rozłącza.
2. `SessionStateMessage` → `ClientRequestPlayerIDMessage` → `AssignPlayerIDAndSlotMessage` → zmiana portów o `UDPPortOffset`.
3. Komenda EditProfile: `DeviceInfoMessage`, prośba o stan awatarów, a potem kroki: imię → awatar → potwierdzenie. Profil wychodzi 2,0 s po potwierdzeniu.
4. Aktywność (`ServerBegin…`) startuje tylko w etapie HOLDING. Po wysłaniu odpowiedzi: HOLDING i ekran LOOK_AT_TV.
5. `ServerRequest…` wysyła bieżący wybór, ale tylko w pasującej aktywności.

### Reguły i timery

| Element | Wartość |
|---|---|
| Koniec czasu | odpowiedź wychodzi przy 0 s; trwający dotyk przedłuża ją do 1,5 s od naciśnięcia; pauza zatrzymuje zegar |
| Finał, zła odpowiedź | blokada 1,0 s, odpowiedź odpada, licznik `NumWrongAnswers` |
| Lód | 5 stuknięć na każde użycie, na każdej odpowiedzi; dopiero po starciu farby |
| Farba | 1 warstwa na użycie; duża plama znika po starciu 60% siatki 64×64, mała 95% siatki 8×8 |
| Bomby | 6, 8, 10, 11, 12 sztuk dla 1–5 użyć; dotknięcie blokuje na 2,0 s; 900 jednostek/s; średnica 586 × 0,41 ≈ 240 jednostek (z pulsowaniem); odbijają się brzegiem, nie środkiem |
| Dziobaki | liczba liter zależy od długości słowa; pierwsza litera zostaje, samogłoski znikają najpierw; ziarno = suma długości × liczba użyć |
| Łączenie | 4 kafelki naraz w 6 miejscach, w kolejności z serwera; blokada 0,5 s po dobrej i 0,75 s po złej parze |
| Szacowanie | `n = ceil((max−min)/krok)`, `i = floor(p·(n+1))`, start z suwakiem na 0,5 |
| Start gry | przytrzymanie 2,0 s |

Jednostki GUI: 2048×1152 przy 16:9 (`GuiConstants.WIDESCREEN_WIDTH`). Port rysuje na płótnie 1920×1080, więc 1 jednostka = 0,9375 (`rules::kUnit`).

### Przeszkadzajki na ekranie odpowiedzi

Odczytane z kodu widoków `TriviaAnswerScreen…` i prefabów w `level1`.

- **Układ:** pasek pytania 110 jednostek, pod nim pole odpowiedzi 2048×1042. Cztery przyciski 906×408, odstęp 76, margines 80.
- **Kolejność od góry:** bomby, farba, lód, przycisk. Dziobaki niczego nie blokują. Lodu nie da się stukać przez farbę.
- **Farba:** każde użycie to jeden z 5 układów (kolejność losowa): 4 duże plamy, po jednej na odpowiedź, i 2 małe. Razem sięgają na całe pole, także poza przyciski. Na środkowej małej widać twarz atakującego. Ściera się tylko wierzchnia warstwa, spod niej wychodzi następna.
- **Ścieranie:** liczy się cały odcinek między dwoma położeniami palca, także gdy palec wyszedł poza plamę. Dwa pociągnięcia przez szerokość zwykle wystarczają. Małe plamy są tylko ozdobą lokalną, nie trafiają do PS4.
- **Lód:** blok 932×454 jest nieprzezroczysty, ale tekst odpowiedzi jest narysowany na nim (z cieniem i dziurami po dziobakach), a pod tekstem twarz atakującego. `Freeze1`–`Freeze5` oznaczają liczbę pozostałych bloków, nie stopień pęknięcia. Pęknięcia (`ice_cracks`) narastają po stuknięciach 1–4, piąte rozbija blok. Oryginał nie pokazuje licznika.

Uproszczenia portu: pęknięcia, połysk farby i odłamki lodu są przybliżone, bez shaderów oryginału. Twarz w lodzie nie jest obracana losowo. Dźwięk ścierania najwyżej co 0,15 s. Nie ma biegających dziobaków, tylko zjedzone litery.

### Portret gracza i numery drzwi

- Po `ClientPlayerProfileMessage` oryginał wysyła `ClientImageResourceContentTransferMessage` {TransferID, ImageGUID (nowy GUID), ImgType = 2}, a potem JPEG (jakość 75) jako transfer o tym id (`PartyGameFlowRequestProcessor.SendProfileInfo`).
- Przed wyborem Power Play PS4 wysyła `ResourceRequirementsMessage` z listą portretów. Test na konsoli z 2 graczami: portret bez nadawcy nie przyszedł i gra stanęła na obu urządzeniach, a PS4 ponawiała listę co 30 s. Że brakowało właśnie portretu ze Switcha, to wniosek z logu.
- Na Vicie portretem jest zdjęcie z przedniej kamery. Oryginał prowadzi: wybór postaci -> podgląd (`AvatarSelectTakeASelfieInstruction`) -> `CAPTURE_CONFIRM` robi zdjęcie, drugi raz zatwierdza; `CANCEL_PHOTO` kasuje je. Dźwięki: 28 TAKE_PHOTO, 8 MISC_CAMERA_BUTTONS, 154 PROFILE_PHOTO_AREA_TRANSITION. To, że wysyłany obraz nie jest odbiciem lustrzanym, jest wyborem portu.
- Filtr zdjęcia: prefaby `<Postać>CameraEffects` (tablica kolorów `LUT_*` 1024x32: czerwony i zielony wygładzone, niebieski zaokrąglony) i `<Postać>CameraProps/Vignette` (`|2(uv-0,5)|² · _Intensity · (1 - maska) · alfa`), u alpinisty też `Mountaineer_SnowCircleSettled` na dolnej połowie. Hot dog ma winietę wyłączoną, a naukowiec o sile 0. Port pomija rekwizyty 3D śledzące twarz, cząsteczki i ruchome tła.
- Bez aparatu port rysuje portret 512 x 512 z wybranej postaci (`Ui::drawOwnPortrait`). Rozmiar jest wyborem portu.
- `DoorIndex` w komunikatach liczy się od 0, obrazy `door_01`..`door_10` od 1. Oryginał dodaje 1 (`BuildFromMessage` obu zdarzeń).

### Układ ekranów

- Ekrany to drzewa NGUI w scenie `level1`: `NGUIRoot/Screens` i `NGUIRoot/Overlays`. Nazwa zaczyna się od numeru, np. `08 TriviaAnswerScreen`.
- Obszar projektowy ma 2048×1152 jednostki, środek układu w środku ekranu, oś Y w górę. Kolejność rysowania: głębokość panelu, głębokość widgetu, kolejność w drzewie.
- Węzły `Mobile` są w scenie wyłączone i włączane dopiero w grze; `Tablet` to wariant na tablety.
- Tło z promieniami, koła, brokat i świecenie to osobne shadery. Kolory tła przysyła konsola: `BackgroundTint`, `PrimaryTint`, `SecondaryTint`.
- `byo-apk/screens.py` zapisuje te drzewa do `ui.json`, `port/core/stage.cpp` je wczytuje, a `port/core/ui_original.cpp` wiąże ze stanem gry.
- Porównanie z oryginałem robiono z podglądem złożonym z danych sceny, nie ze zrzutami z telefonu.

### Osobliwości oryginału

- Pozycje liter w wyrazach po spacji są liczone bez odjęcia spacji, więc dziury przesuwają się w prawo. Port to zachowuje.
- Potwierdzenia pakietów powyżej 128 części mają w oryginale błędną maskę. Port wysyła poprawną.

### Wnioski niepotwierdzone odczytem

- Pary awatar–grafika: MAGICIAN → `wizard`, GOFF → `princess`, LOVER → `skulllady` (ostatnie dwie potwierdzone sceną i slajdami `Slide1_Gof`/`Slide1_Lov`).
- Przejście do LOOK_AT_TV zaraz po potwierdzeniu Power Play.
- Kolory z atlasu `GuiKipTintMaskAtlas` (bomby): dobrane na oko, shadera nie odczytano.
- `Culprits` w `PowerPlays` traktowane jako numery miejsc graczy (`SlotIndex`); od tego zależy tylko, czyja twarz jest na farbie i w lodzie.
- Kolejność poziomów pęknięć w kanale czerwonym `ice_cracks`.

## Do ustalenia

- Port TCP sesji Companion i to, czy gra jej używa. Port jej nie potrzebuje do wyszukiwania i dołączania według powyższego opisu.
- Zachowanie z prawdziwą PS4: potwierdzone wyszukiwanie, dołączanie, profil, wybór kategorii, pytanie i Kontra. Niesprawdzone: sortowanie, łączenie, finał, nowy wygląd i ścieranie farby, wybór języka, ekrany w układzie oryginału. Power Play działały w teście użytkownika (farba i lód).
- Format `GUQData` (ilustracje w pytaniach na szacowanie).
