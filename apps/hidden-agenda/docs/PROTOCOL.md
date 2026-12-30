# Protokół gry „Ukryty Plan”

Ustalony z `libUE4.so` aplikacji 1.07 (klasy `ASocketConnection` i `FSocketListener`). Nazwy w kodzie portu: `port/core/link.hpp`.

- Pakiet UDP: `u32` typ + 1000, `u32` długość całości, treść. Liczby little endian.
- `str`: `u32` długość i UTF-8 bez zera; `fixed`: liczba razy 4096 jako `i32`; `colour`: cztery `i32`, każda razy 1024.
- Porty: PS4 rozgłasza się na 8889, a telefon odbiera na 8890. Łączenie idzie na port 8890 PS4, dalsza rozmowa na port podany w `Handshake` (zwykle 8891 + miejsce).
- PS4 odpowiada na `Ping` (typ 9) pakietem `Broadcast` wysłanym wprost na port 8889. Port z tego korzysta, gdy sieć nie przepuszcza rozgłoszeń.

- 0 broadcast: u32 1012, str computer, str gameIdentifier, u8 n=6, n\*(colour, u8 available, str playerName, str connectionId), u8 flags(bit0: no new connections: if server known & we are not in list -> removed). known key = computer name; timeout 5s
- 1 heartbeat (both, every 1 s; no server hb 5 s -> Disconnect state5)
- 2 connect: 4\*u32 machineId, str name, u8 slot, str connectionId ; retry each 1 s, 5 tries
- 3 handshake: i32 slot, u32 serverPort, colour -> state 3, send 1008 (repeat 1 s until 1009)
- 4 diagnostic: i32 n, fixed, fixed -> reply n+1 while n<100 (mine: n+1, same first fixed, own time)
- 5 network transition -> state 4 (paused hb timeouts); hb after 1s -> state 3
- 6 sync request: str key; key != current -> show ack button (IsShowingGenericAck); same & not showing -> resend 6(key)
- 7 wait request: str key,i32 index each 1 s; 8 response same -> done
- 9 ping access point 192.168.52.1/53.1:8890, 1/s if allowed, answered by type 0 to :8889
- 1000 movement: fixed lifetime,u32 touching,fixed x\*2\*dpi,y\*2\*dpi, fixed x/viewW, y/viewH, i32 finger
- 1002 takeover request (empty)
- 1003 status: i32 n; n\*i32 score; u32 takeoverCredits; fixed takeoverFraction; u8 showInteractionIcon; str hint(HintInfo+10); u8 canUseTakeover; u8 hasTakenOver; u8 hiddenAgendaStatus; u8 goalStatus; u8 pauseStatus; str synopsis; str hint0; u8 hintIcon; u8 showScore; u8 showPauseButton ; goal ->3 (from !=3): chosenPrediction=-1,predictionStatus=3
- 1004 agenda: u32 id, str hintString(description), u8 hasAgenda, i32 value, u8 icon, str title(currentAgendaString); ack 1005 u32 id. id changed: store,(id==0 -> ack now; else if agendaStatus==3 -> 0); id same && last==id -> ack
- AcknowledgeHiddenAgenda(): last=current; send 1005
- 1006 prediction: u32 n; n==0: i32 uid; if status==3 send ack 1007 else status=2; n>0: n\*(u32 id,str text(+18),str title(+8),str difficulty(+28),i32 value,u8 icon), i32 uid ; uid==last&&status==1 -> ack; else status=0, chosen=-1
- ack 1007: u32 id of chosen or -1
- 1014 role: i32 sync (new -> status=3), u32 n; n==0: status==3 -> ack else status=2; status==1 -> ack; else list n\*(u32 id,str text(+18),str title(+8)) status 0; ack 1015 u32
- 1016 trust: same; n\*(u32 id,str name,colour); ack 1017 u32
- 1008 initial: u32 icon, str name  1009: u8 ok, str hint10, u32 agendaId, str agendaTitle, i32 chosenPrediction, str predText,str predTitle,str predDifficulty,i32 value, i32 chosenRole,str roleText,str roleTitle,u8 hasAgenda,u32 credits,str synopsis,str hint0,u8 hintIcon,u8 predIcon,str language
- 1010 pause u8 want -> 1011 u8 (==want -> done), repeat 1 s;  1012 quit i32 ++id -> 1013 i32
- 1018 bio /1020 ripple /1022 clue: u32 uid,i32 lockedCount,u8 n,n\*(u32 id,u8 picture,str title,str subtitle,i32 order,i32 np,np\*str); ack type+1 u32 uid. sort: real first,new first,order asc; padding ids 0xFFFF0000+i, picture 0x80
- 1024 language str,synopsis str(refresh) -> 1025 str language; 1026 clear logbook ->1027; 2000 game id str; 2001 game end
- choose X: chosen=i, ack; status 2->3, 0->1.  status meaning: 0 offered,1 chosen,2 none,3 resync
- Disconnect: status 5, all 2/-1, agenda 0, colour default. canConnect: state 1|5. ServerList: 0,1,5. connected: 3|4 && !sendingInitial. canUseTakeover: credits!=0&&flag
- newAgenda: cur!=0&&last!=cur; results: cur==0&&last!=cur; available: cur!=0&&last==cur&&status!=3
