#include <SoftwareSerial.h>
#include <DFRobotDFPlayerMini.h>
#include <Ultrasonic.h>
 
SoftwareSerial mySerial(8, 9); // RX (D8 <- TX do DFPlayer), TX (D9 -> RX do DFPlayer, com resistor de 1k)
DFRobotDFPlayerMini player;
 
Ultrasonic ultrasonic(11, 12); // TRIG = 11, ECHO = 12
 
// Botões
const int BTN1 = 6;       // áudio 2
const int BTN2 = 4;        // áudio 3
const int BTN_IDIOMA = 5;  // troca de idioma
 
// Arquivos dentro de cada pasta de idioma
const int ARQ_APROXIMACAO = 1;
const int ARQ_BOTAO1 = 2;
const int ARQ_BOTAO2 = 3;
const int ARQ_IDIOMA = 4;
 
const int NUM_IDIOMAS = 3;   // 1 = PT, 2 = EN, 3 = ES
int idioma = 1;
 
// Volume (0 a 30). 20 evita queda de tensão no DFPlayer.
const int VOLUME = 20;
 
// Distâncias e tempos
const int DIST_ATIVAR = 20;                // cm: começa o áudio 1
const int DIST_PARAR = DIST_ATIVAR + 10;   // cm: acima disso a pessoa "se afastou"
const unsigned long TEMPO_PARAR = 500;     // ms longe antes de parar o áudio 1
const unsigned long TEMPO_AUSENTE = 2000;  // ms longe antes de rearmar o sensor
 
// Proteções contra repique e excesso de comandos
const unsigned long DEBOUNCE = 200;        // ms mínimos entre cliques
const unsigned long INTERVALO_CMD = 200;   // ms mínimos entre comandos ao DFPlayer
 
bool pessoaPerto = false;      // trava: impede repetir o áudio 1
bool audio1Tocando = false;    // true só antes de qualquer botão ser apertado
 
unsigned long ultimaLeitura = 0;
unsigned long ultimaPresenca = 0;
unsigned long ultimoBotao = 0;
unsigned long ultimoComando = 0;
 
bool ant1 = HIGH, ant2 = HIGH, antIdioma = HIGH;
 
// Nome do idioma para mostrar no Serial
const char* nomeIdioma(int pasta) {
  switch (pasta) {
    case 1: return "Portugues";
    case 2: return "Ingles";
    case 3: return "Espanhol";
    default: return "?";
  }
}
 
// Toca o áudio, mostra no Serial a pasta e o arquivo, e evita comandos colados
void tocar(int pasta, int arquivo) {
  if (millis() - ultimoComando < INTERVALO_CMD) {
    Serial.println("Comando ignorado (muito rapido)");
    return;
  }
  ultimoComando = millis();
 
  Serial.print("Tocando: pasta 0");
  Serial.print(pasta);
  Serial.print(" (");
  Serial.print(nomeIdioma(pasta));
  Serial.print("), arquivo 00");
  Serial.print(arquivo);
  Serial.println(".mp3");
  player.playFolder(pasta, arquivo);
}
 
// Mostra no Serial mensagens e erros do DFPlayer
void printDetail(uint8_t type, int value) {
  switch (type) {
    case TimeOut:
      Serial.println("DFPlayer: sem resposta (timeout)");
      break;
    case DFPlayerPlayFinished:
      Serial.print("DFPlayer: terminou o arquivo ");
      Serial.println(value);
      break;
    case DFPlayerError:
      Serial.print("DFPlayer erro: ");
      switch (value) {
        case Busy:             Serial.println("cartao nao encontrado"); break;
        case FileMismatch:     Serial.println("arquivo nao encontrado"); break;
        case CheckSumNotMatch: Serial.println("erro de comunicacao"); break;
        default:               Serial.println(value); break;
      }
      break;
    default:
      break;
  }
}
 
void setup() {
  Serial.begin(9600);
  mySerial.begin(9600);
 
  pinMode(BTN1, INPUT_PULLUP);
  pinMode(BTN2, INPUT_PULLUP);
  pinMode(BTN_IDIOMA, INPUT_PULLUP);
 
  Serial.println("Iniciando DFPlayer...");
  if (!player.begin(mySerial)) {
    Serial.println("Erro: verifique as ligacoes e o cartao SD.");
    while (true);
  }
 
  player.volume(VOLUME);
  Serial.println("Pronto!");
}
 
// Retorna true só no instante do clique, ignorando repique
bool clicou(int pino, bool &anterior) {
  bool atual = digitalRead(pino);
  bool evento = (anterior == HIGH && atual == LOW && millis() - ultimoBotao > DEBOUNCE);
  if (evento) ultimoBotao = millis();
  anterior = atual;
  return evento;
}
 
void loop() {
  // Mensagens e erros do DFPlayer
  if (player.available()) {
    printDetail(player.readType(), player.read());
  }
 
  // ---------- BOTÕES (checados primeiro, antes do sensor) ----------
  if (clicou(BTN1, ant1)) {
    audio1Tocando = false;
    Serial.println("Botao 1: audio 2");
    tocar(idioma, ARQ_BOTAO1);
  }
 
  if (clicou(BTN2, ant2)) {
    audio1Tocando = false;
    Serial.println("Botao 2: audio 3");
    tocar(idioma, ARQ_BOTAO2);
  }
 
  if (clicou(BTN_IDIOMA, antIdioma)) {
    audio1Tocando = false;
    idioma++;
    if (idioma > NUM_IDIOMAS) idioma = 1;
    Serial.print("Idioma: ");
    Serial.println(idioma);
    tocar(idioma, ARQ_IDIOMA);
  }
 
  // ---------- SENSOR DE PROXIMIDADE (lê a cada 150 ms) ----------
  if (millis() - ultimaLeitura >= 150) {
    ultimaLeitura = millis();
    int distance = ultrasonic.read(); // cm
 
    // Pessoa dentro da zona de presença (1 a 30 cm)
    if (distance > 0 && distance <= DIST_PARAR) {
      ultimaPresenca = millis();
    }
 
    // Toca o áudio 1 só na primeira detecção (a 20 cm ou menos)
    if (!pessoaPerto && distance > 0 && distance <= DIST_ATIVAR) {
      pessoaPerto = true;
      audio1Tocando = true;
      Serial.println("Pessoa detectada: audio 1");
      tocar(idioma, ARQ_APROXIMACAO);
    }
 
    // Pessoa se afastou e nenhum botão foi apertado: para o áudio 1
    if (audio1Tocando && millis() - ultimaPresenca > TEMPO_PARAR) {
      audio1Tocando = false;
      player.stop();
      ultimoComando = millis();
      Serial.println("Pessoa se afastou: audio 1 parado");
    }
 
    // Rearma o sensor depois de 2 s longe e volta para o português
    if (pessoaPerto && millis() - ultimaPresenca > TEMPO_AUSENTE) {
      pessoaPerto = false;
      idioma = 1;
      Serial.println("Sensor rearmado, idioma: portugues");
    }
  }
}
