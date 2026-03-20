UNREAL AUTOTUNE: SPECYFIKACJA ARCHITEKTURY (IPC + ZERO-SHOT + SMART CACHE)

Typ projektu: Wtyczka VST3/AU (C++ JUCE) komunikująca się z lokalnym backendem AI (.exe w Pythonie).
Główny paradygmat: Wtyczka to tylko "inteligentna rura" i zarządzanie buforami. Całe ciężkie przetwarzanie odbywa się asynchronicznie w procesie Python.

1. ARCHITEKTURA SYSTEMU I WORKFLOW

Wtyczka działa w oparciu o architekturę Klient (C++) - Serwer (Python) z wykorzystaniem Zero-Shot Voice Conversion.

Tryb Capture (Renderowanie w tle): Użytkownik puszcza wokal. Wtyczka przepuszcza sygnał, w tle wysyła audio do Pythona. Python stroi dźwięk i podmienia barwę, a gotowy plik zapisuje do lokalnego Cache. Latencja obliczeń: do 3 sekund (zarządzane przez PDC - Plugin Delay Compensation).

Tryb Playback (Odsłuch z bufora): Przy ponownym odtworzeniu tego samego fragmentu, wtyczka omija procesowanie AI. Odczytuje gotowy dźwięk bezpośrednio z lokalnego bufora na podstawie pozycji głowicy (Playhead) i Hasha dźwięku. Latencja: 0 ms. Obciążenie CPU: ~0%.

2. KOMPONENT C++ (WTYCZKA JUCE) - KLUCZOWE KLASY DO NAPISANIA

A. TimbreHarvester (Auto-Profilowanie Główne)

Zbieracz "odcisku barwy" (Speaker Prompt) w locie.

Działanie: Analizuje wpadający AudioBuffer<float>. Używa prostego detektora RMS i stabilności (Zero-Crossing/YIN), aby odrzucić ciszę, oddechy i spółgłoski. Szuka tylko czystych, bogatych harmonicznie samogłosek.

Storage: Zapisuje je do wewnętrznego bufora kołowego (np. max 10 sekund). Gdy uzbiera próbkę, wysyła paczkę referencyjną do Pythona w celu wyciągnięcia wektora barwy.

B. AudioCacheManager (Silnik Zero-Latency)

Zarządza logiką buforowania.

Działanie: W metodzie processBlock pobiera AudioPlayHead oraz liczy skrót (np. xxHash) nadchodzącego bloku.

Logika: Szuka w std::unordered_map gotowego bloku dla potrójnego klucza: [Hash_Surowego_Audio + Aktualne_BPM + Pozycja_Względna]. Jeśli istnieje -> odtwarza (needsProcessing = false). Jeśli nie -> zgłasza potrzebę wyrenderowania.

C. IPCConnector (Komunikacja)

Technologia: Oparta na MemoryMappedFile (błyskawiczny transfer bloków) oraz sygnałach sterujących przez pakiety UDP lub lokalne sockety ZeroMQ (cppzmq).

D. OffsetPitchShifter (DSP przed AI)

Algorytm zachowujący naturalną mikro-dynamikę (Micro-Pitch Preservation). Oblicza stały offset (np. +15 centów) dla nuty i przesuwa krzywą wraz z wibrato, bez sztucznego spłaszczania do zera.

3. KOMPONENT PYTHON (BACKEND AI)

Silnik Inferencyjny: Modele typu Flow-Matching / CosyVoice (Zero-Shot).

Ekstrakcja F0: Algorytm FCPE (Fast-Crepe).

Funkcje ratunkowe: Wsparcie dla "Manual Override" (wczytanie z pliku WAV próbki barwy dla słabych wokalistów) oraz "Timbre Blending" (interpolacja barwy amatora z profesjonalnym wektorem ukrytym w backendzie).

4. KRYTYCZNE WEKTORY AWARII (DO UWZGLĘDNIENIA W KODZIE)

A. Śmierć przez "Cache Invalidation Hell"

Problem: Zmiana suwaka "Retune Speed" przez użytkownika unieważnia Cache. Czekanie 3 sekund na render po każdym drgnięciu gałki niszczy workflow.
Rozwiązanie: Wdrożenie asynchronicznego "Ghost Renderu". Podczas kręcenia gałkami (isUserTweakingParams), wtyczka przełącza się na suchy algorytm DSP. Render AI odpala się dopiero przy onMouseUp.

B. Chaos Głowicy w DAW (Playhead Drifting)

Problem: Zmiana tempa (BPM) rozwala synchronizację z Cache.
Rozwiązanie: Identyfikator w Cache musi uwzględniać Hash Audio, BPM i absolutną pozycję. Cache znajduje się w folderze %APPDATA%/UnrealAutotune/Cache.

C. Zbieranie Śmieci przez Harvester

Rozwiązanie: Rygorystyczny Spectral Centroid odrzucający bloki z energią powyżej 4-5 kHz (hi-haty z przesłuchów).

D. Procesy Zombie (OOM z powodu backendu)

Rozwiązanie: System Heartbeat. Wtyczka VST co 1 sekundę wysyła ping "ŻYJĘ" po ZMQ. Brak pingu przez 3 sekundy = proces Pythona popełnia samobójstwo i zwalnia VRAM.