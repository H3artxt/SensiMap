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
const int PIN_RELE = 10;   // ligado ao IN1 (e IN2, se usar os 2 canais) do módulo relé
 
// Lógica do módulo relé (a maioria dos módulos azuis aciona em LOW)
// Se funcionar invertido (mudo no áudio 1 e tocando nos botões), basta trocar HIGH por LOW aqui:
const int RELE_FALANTE = HIGH; // relé em repouso: COM -> NC (alto-falante ligado)
const int RELE_FONE    = LOW;  // relé acionado:   COM -> NO (alto-falante cortado, fone ligado)
 
// Volumes (0 a 30)
const int VOL_FALANTE = 22; // evita queda de tensão no DFPlayer
const int VOL_FONE    = 25; // volume confortável no ouvido (ajuste se achar baixo/alto)
 
// Arquivos dentro de cada pasta de idioma
const int ARQ_APROXIMACAO = 1;
const int ARQ_BOTAO1 = 2;
const int ARQ_BOTAO2 = 3;
const int ARQ_IDIOMA = 4;
 
const int NUM_IDIOMAS = 3;   // 1 = PT, 2 = EN, 3 = ES
int idioma = 1;
 
// Distâncias e tempos
const int DIST_ATIVAR = 20;                // cm: começa o áudio 1
const int DIST_PARAR = DIST_ATIVAR + 20;   // cm: acima disso a pessoa "se afastou" (margem de 20 cm)
const unsigned long TEMPO_PARAR = 2000;    // ms contínuos longe antes de parar o áudio 1
const unsigned long TEMPO_AUSENTE = 3000;  // ms longe antes de rearmar o sensor (sempre maior que TEMPO_PARAR)
const unsigned long INTERVALO_SENSOR = 100; // ms entre leituras do sensor (o HC-SR04 precisa de mais de 60 ms)
 
// Filtro do sensor: usa a MEDIANA das últimas leituras, então leituras erradas isoladas são ignoradas
const int N_LEITURAS = 5;
const bool DEBUG_DISTANCIA = false;        // true = mostra no Serial a distância bruta e a filtrada
 
// Proteções contra repique e excesso de comandos
const unsigned long DEBOUNCE = 200;        // ms mínimos entre cliques
const unsigned long INTERVALO_CMD = 200;   // ms mínimos entre comandos ao DFPlayer
const unsigned long ESPERA_COMANDO = 150;  // ms de espera depois de mudar o volume, antes do play
 
bool pessoaPerto = false;      // trava: impede repetir o áudio 1
bool audio1Tocando = false;    // true só enquanto o áudio 1 está tocando no falante
bool modoFone = false;         // true quando o relé já virou para o fone
 
unsigned long ultimaLeitura = 0;
int leituras[N_LEITURAS];      // últimas leituras do sensor
int idxLeitura = 0;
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
 
void ativarModoFone() {
  if (!modoFone) {
    modoFone = true;
    digitalWrite(PIN_RELE, RELE_FONE);
    player.volume(VOL_FONE);
    delay(ESPERA_COMANDO); // dá tempo para o DFPlayer processar o volume antes do próximo play
    Serial.println(">> Relé acionado: MODO FONE");
  }
}
 
void ativarModoFalante() {
  modoFone = false;
  digitalWrite(PIN_RELE, RELE_FALANTE);
  player.volume(VOL_FALANTE);
  delay(ESPERA_COMANDO);
  Serial.println(">> Relé em repouso: MODO ALTO-FALANTE");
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
 
// Mostra no Serial mensagens e erros do DFPlayer e detecta o fim do Áudio 1
void printDetail(uint8_t type, int value) {
  switch (type) {
    case TimeOut:
      Serial.println("DFPlayer: sem resposta (timeout)");
      break;
    case DFPlayerPlayFinished:
      Serial.print("DFPlayer: terminou o arquivo ");
      Serial.println(value);
      // Assim que o áudio 1 termina, troca automaticamente para o fone
      if (audio1Tocando) {
        audio1Tocando = false;
        ativarModoFone();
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
 
  pinMode(BTN1, INPUT_PULLUP);
  pinMode(BTN2, INPUT_PULLUP);
  pinMode(BTN_IDIOMA, INPUT_PULLUP);
  pinMode(PIN_RELE, OUTPUT);
  for (int i = 0; i < N_LEITURAS; i++) leituras[i] = 999; // começa sem ninguém na frente
  digitalWrite(PIN_RELE, RELE_FALANTE); // garante que já liga no modo alto-falante
 
  Serial.println("Iniciando DFPlayer...");
  // false = ACK desligado: o Arduino não espera confirmação de cada comando.
  // Isso elimina o "sem resposta (timeout)" depois de stop() e volume().
  // Obs.: com o ACK desligado, o begin() não avisa se o DFPlayer estiver desconectado.
  if (!player.begin(mySerial, false)) {
    Serial.println("Erro: verifique as ligacoes e o cartao SD.");
    while (true);
  }
 
  ativarModoFalante();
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
 
// Mediana das últimas N_LEITURAS leituras (ignora leituras isoladas erradas)
int distanciaFiltrada() {
  int copia[N_LEITURAS];
  for (int i = 0; i < N_LEITURAS; i++) copia[i] = leituras[i];
  for (int i = 0; i < N_LEITURAS - 1; i++) {
    for (int j = i + 1; j < N_LEITURAS; j++) {
      if (copia[j] < copia[i]) { int t = copia[i]; copia[i] = copia[j]; copia[j] = t; }
    }
  }
  return copia[N_LEITURAS / 2];
}
 
void loop() {
  // Mensagens e erros do DFPlayer (detecta fim do Áudio 1)
  if (player.available()) {
    printDetail(player.readType(), player.read());
  }
 
  // ---------- BOTÕES (checados primeiro, antes do sensor) ----------
  if (clicou(BTN1, ant1)) {
    audio1Tocando = false;
    ativarModoFone();
    Serial.println("Botao 1: audio 2");
    tocar(idioma, ARQ_BOTAO1);
  }
 
  if (clicou(BTN2, ant2)) {
    audio1Tocando = false;
    ativarModoFone();
    Serial.println("Botao 2: audio 3");
    tocar(idioma, ARQ_BOTAO2);
  }
 
  if (clicou(BTN_IDIOMA, antIdioma)) {
    audio1Tocando = false;
    ativarModoFone();
    idioma++;
    if (idioma > NUM_IDIOMAS) idioma = 1;
    Serial.print("Idioma: ");
    Serial.println(idioma);
    tocar(idioma, ARQ_IDIOMA);
  }
 
  // ---------- SENSOR DE PROXIMIDADE (1 leitura a cada 100 ms, com filtro) ----------
  if (millis() - ultimaLeitura >= INTERVALO_SENSOR) {
    ultimaLeitura = millis();
    int bruta = ultrasonic.read(); // cm
    if (bruta <= 0) bruta = 999;   // sem eco = nada na frente
    leituras[idxLeitura] = bruta;
    idxLeitura = (idxLeitura + 1) % N_LEITURAS;
    int distance = distanciaFiltrada();
 
    if (DEBUG_DISTANCIA) {
      Serial.print("Dist bruta: ");
      Serial.print(bruta);
      Serial.print(" | filtrada: ");
      Serial.println(distance);
    }
 
    // Pessoa dentro da zona de presença (1 a 40 cm)
    if (distance > 0 && distance <= DIST_PARAR) {
      ultimaPresenca = millis();
    }
 
    // Toca o áudio 1 no alto-falante só na primeira detecção (a 20 cm ou menos)
    if (!pessoaPerto && distance > 0 && distance <= DIST_ATIVAR) {
      pessoaPerto = true;
      audio1Tocando = true;
      ativarModoFalante();   // a próxima pessoa sempre começa no alto-falante
      Serial.println("Pessoa detectada: audio 1");
      tocar(idioma, ARQ_APROXIMACAO);
    }
 
    // Pessoa se afastou antes de terminar o áudio 1 (e sem apertar botão): para o áudio 1
    if (audio1Tocando && millis() - ultimaPresenca > TEMPO_PARAR) {
      audio1Tocando = false;
      player.stop();
      ultimoComando = millis();
      Serial.println("Pessoa se afastou: audio 1 parado");
    }
 
    // Rearma o sensor depois de 3 s longe (TEMPO_AUSENTE).
    // NÃO para o áudio e NÃO volta para o alto-falante: o áudio do botão continua só no fone.
    // O relé só volta para o alto-falante quando a próxima pessoa for detectada (bloco acima).
    if (pessoaPerto && millis() - ultimaPresenca > TEMPO_AUSENTE) {
      pessoaPerto = false;
      audio1Tocando = false;
      idioma = 1;
      Serial.println("Sensor rearmado, idioma: portugues");
    }
  }
}