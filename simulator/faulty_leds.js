// Wadliwe / pominięte diody na linii danych (mostek, brak chipa) —
// SYNCHRONIZUJ RĘCZNIE z FAULTY_LED_RIGHT_PGM / FAULTY_LED_LEFT_PGM w
// firmware/mustangLEDTailLights/mustangLEDTailLights.ino (obecnie ok. linii
// 589-590). Numery FIZYCZNE na linii danych (0..NUMPIXELS-1), w dowolnej
// kolejności. Brak usterek: pusta tablica [].
//
// Ta tabela wpływa na to, gdzie na siatce 16x8 wyświetli się "dziura" po
// martwej diodzie i o ile przesuną się diody za nią (patrz remapStripIndex()
// w firmware i w skrypcie index.html) — jeśli edytujesz jedną kopię, edytuj
// też drugą, inaczej animacje w symulatorze znów zaczną się rozjeżdżać.

const FAULTY_LED_RIGHT = [31];
const FAULTY_LED_LEFT  = [];
