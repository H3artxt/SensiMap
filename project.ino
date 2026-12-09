#include <SoftwareSerial.h>
#include <DFRobotDFPlayerMini.h>
#include <Ultrasonic.h>

SoftwareSerial mySerial(8, 9); // RX (D8 <- TX do DFPlayer), TX (D9 -> RX do DFPlayer, com resistor de 1k)
DFRobotDFPlayerMini player;

Ultrasonic ultrasonic(11, 12); // TRIG = 11, ECHO = 12

// Botões e Relé
const int BTN1 = 6;        // áudio 2
const int BTN2 = 4;        // áudio 3
const int BTN_IDIOMA = 5;  // troca de idioma
const int PIN_RELE = 10;   // ligado ao IN1 do módulo relé

// A maioria dos módulos relé azuis aciona em LOW.
// Se funcionar ao contrário (mudo no áudio 1 e tocando depois), mude para false:
const bool RELE_ATIVO_EM_LOW = true;

// Arquivos dentro de cada pasta de idioma
const int ARQ_APROXIMACAO = 1;
const int ARQ_BOTAO1 = 2;
const int ARQ_BOTAO2 = 3;
const int ARQ_IDIOMA = 4;

const int NUM_IDIOMAS = 3;   // 1 = PT, 2 = EN, 3 = ES
int idioma = 1;

// Volume (0 a 30). 20 evita queda de tensão no DFPlayer.
const int VOLUME = 30;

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

// Liga ou muta os alto-falantes (ligados em COM e NC do relé)
void ligarAltoFalantes(bool ligar) {
  if (ligar) {
    // Relé em repouso -> COM encostado em NC -> alto-falantes tocando
    digitalWrite(PIN_RELE, RELE_ATIVO_EM_LOW ? HIGH : LOW);
  } else {
    // Relé acionado -> COM abre de NC -> alto-falantes mudos (só fone toca)
    digitalWrite(PIN_RELE, RELE_ATIVO_EM_LOW ? LOW : HIGH);
  }
}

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
      // Assim que o áudio 1 acaba, corta os alto-falantes e deixa só o fone
      if (audio1Tocando) {
        audio1Tocando = false;
        ligarAltoFalantes(false);
        Serial.println("Audio 1 acabou -> Alto-falantes mudos (som so no fone)");
      }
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

  pinMode(PIN_RELE, OUTPUT);
  ligarAltoFalantes(true); // começa com alto-falantes prontos para o áudio 1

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

  // ---------- BOTÕES (se apertar antes do áudio 1 acabar, já passa pro fone) ----------
  if (clicou(BTN1, ant1)) {
    audio1Tocando = false;
    ligarAltoFalantes(false);
    Serial.println("Botao 1: audio 2");
    tocar(idioma, ARQ_BOTAO1);
  }

  if (clicou(BTN2, ant2)) {
    audio1Tocando = false;
    ligarAltoFalantes(false);
    Serial.println("Botao 2: audio 3");
    tocar(idioma, ARQ_BOTAO2);
  }

  if (clicou(BTN_IDIOMA, antIdioma)) {
    audio1Tocando = false;
    ligarAltoFalantes(false);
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
      ligarAltoFalantes(true);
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

    // Rearma o sensor depois de 2 s longe, volta para português e religa alto-falantes
    if (pessoaPerto && millis() - ultimaPresenca > TEMPO_AUSENTE) {
      pessoaPerto = false;
      idioma = 1;
      ligarAltoFalantes(true);
      Serial.println("Sensor rearmado, idioma: portugues");
    }
  }
}
