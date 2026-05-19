#include <windows.h>    //la libreria mas importante, porque sin ella, este juego practicamente no existiria tal como esta, porque aporta:
                        //la ventana del programa, el dibujo, el sistema de eventos, utilidades de colision, temporizador para refrescar el juego
#include <algorithm>
#include <cmath>        //para el disparo y distancias
#include <ctime>
#include <string>
#include <vector>       //lista dinamicas de edificios

using namespace std;

// Vec2 = "Vector 2D".
// Se usa para guardar una posicion o velocidad con dos componentes:
// x = eje horizontal, y = eje vertical.
struct Vec2 {
    float x;
    float y;
};

// Building = "edificio".
// rect guarda el area que ocupa en pantalla y color su color de dibujo.
struct Building {
    RECT rect;
    COLORREF color;
};

// Player = "jugador".
// Guarda toda la informacion necesaria de cada personaje durante la partida.
struct Player {
    Vec2 pos;              // pos = position = posicion del jugador en pantalla.
    float angle;           // angle = angulo del disparo en grados.
    float power;           // power = potencia del disparo.
    int health;            // health = vida o salud restante.
    bool alive;            // alive = indica si el jugador sigue vivo.
    int damageFlashTimer;  // Tiempo del efecto visual rojo al recibir dano.
    int damageTextTimer;   // Tiempo del texto flotante que muestra el dano.
    int lastDamageTaken;   // Ultimo dano recibido, para dibujarlo en pantalla.
};

// Projectile = "proyectil".
// En este juego el proyectil es la banana lanzada por un jugador.
struct Projectile {
    Vec2 pos;      // Posicion actual de la banana.
    Vec2 vel;      // vel = velocity = velocidad de la banana.
    bool active;   // active = indica si la banana sigue en vuelo.
};

// RisingObstacle = "obstaculo emergente".
// Son las columnas que aparecen por un tiempo para complicar los tiros.
struct RisingObstacle {
    RECT baseRect;
    RECT activeRect;
    bool active;
    int buildingIndex;
    int height;
};

enum GameState {
    STATE_MENU,
    STATE_PLAYING,
    STATE_ROUND_OVER
};

class GorillaGame {
public:
    // Constantes principales del juego.
    // El prefijo k suele usarse para indicar "constante".
    static const int kScreenWidth = 1280;
    static const int kScreenHeight = 760;
    static const int kHudHeight = 110;
    static const int kGroundY = 700;
    static const int kBuildingCount = 11;
    static const int kPlayerRadius = 16;
    static const int kObstacleCount = 2;


    GorillaGame() {
        srand(static_cast<unsigned int>(time(nullptr)));
        resetMatch();
    }

    void update(HWND hwnd) {
        DWORD now = GetTickCount();
        updateObstacleCycle(now);
        updateDamageEffects();

        if (state != STATE_PLAYING) {
            return;
        }

        if (projectile.active) {
            simulateProjectile(hwnd);
        }
    }

    void onKeyDown(WPARAM key) {
        if (key < 256) {
            keys[key] = true;
        }

        if (key == VK_RETURN && state == STATE_MENU) {
            resetMatch();
            state = STATE_PLAYING;
            message = "Turno del Jugador 1. Ajusta angulo y potencia.";
            return;
        }

        if (key == 'R') {
            resetMatch();
            state = STATE_PLAYING;
            message = "Partida reiniciada.";
            return;
        }

        if (state == STATE_ROUND_OVER && key == VK_RETURN) {
            resetMatch();
            state = STATE_PLAYING;
            message = "Nueva partida iniciada.";
            return;
        }

        if (state != STATE_PLAYING) {
            return;
        }

        if (projectile.active) {
            return;
        }

        Player& current = players[currentPlayer];

        switch (key) {
            case VK_LEFT:
            case 'A':
                if (currentPlayer == 0) {
                    current.angle = clamp(current.angle + 2.0f, 15.0f, 165.0f);
                } else {
                    current.angle = clamp(current.angle - 2.0f, 15.0f, 165.0f);
                }
                break;

            case VK_RIGHT:
            case 'D':
                if (currentPlayer == 0) {
                    current.angle = clamp(current.angle - 2.0f, 15.0f, 165.0f);
                } else {
                    current.angle = clamp(current.angle + 2.0f, 15.0f, 165.0f);
                }
                break;

            case VK_UP:
            case 'W':
                current.power = clamp(current.power + 1.0f, 12.0f, 100.0f);        // Modifique la potencia de la anterior (65 como maxima) a 100 como maxima
                break;

            case VK_DOWN:
            case 'S':
                current.power = clamp(current.power - 1.0f, 12.0f, 100.0f);
                break;

            case VK_SPACE:
            case 'F':
                fireProjectile();
                break;
        }
    }

    void onKeyUp(WPARAM key) {
        if (key < 256) {
            keys[key] = false;
        }
    }

    void draw(HDC hdc, RECT clientRect) {
        HDC memDC = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, clientRect.right, clientRect.bottom);
        HGDIOBJ oldBmp = SelectObject(memDC, bmp);

        drawBackground(memDC, clientRect);
        drawBuildings(memDC);
        drawObstacles(memDC);
        drawPlayers(memDC);
        drawProjectile(memDC);
        drawHud(memDC, clientRect);
        drawOverlay(memDC, clientRect);

        BitBlt(hdc, 0, 0, clientRect.right, clientRect.bottom, memDC, 0, 0, SRCCOPY);

        SelectObject(memDC, oldBmp);
        DeleteObject(bmp);
        DeleteDC(memDC);
    }

    

private:
    vector<Building> buildings;              // Lista dinamica de edificios del escenario.
    Player players[2];                       // Arreglo con los 2 jugadores de la partida.
    Projectile projectile;                   // Banana actualmente disparada.
    RisingObstacle obstacles[kObstacleCount];// Obstaculos temporales del escenario.
    bool keys[256] = {};                     // Estado de teclas del teclado.
    int currentPlayer = 0;                   // Jugador actual: 0 = jugador 1, 1 = jugador 2.
    GameState state = STATE_MENU;            // Estado actual del juego.
    string message;                          // Texto informativo mostrado al usuario.
    DWORD obstacleCycleStart = 0;            // Momento en que empezo el ciclo de obstaculos.
    DWORD roundOverAt = 0;                   // Momento en que termino la ronda.
    float viento = 0.0f;                     // MEJORA LIBRE   <-------------------------------------------------------------------

    // Reinicia toda la partida.
    // Es importante porque deja el juego en un estado valido desde el comienzo.
    void resetMatch() {
        fill(keys, keys + 256, false);
        message = "Presiona ENTER para comenzar.";
        projectile.active = false;
        currentPlayer = 0;
        state = STATE_MENU;
        roundOverAt = 0;
        generateBuildings();
        placePlayers();
        resetObstacles();
        obstacleCycleStart = GetTickCount();
        viento = 0.0f;                      // MEJORA LIBRE   <-------------------------------------------------------------------
    }

    void prueba(){
        //prueba de cambio de linea 
    }
    // Genera la ciudad con edificios de distintos anchos, alturas y colores.
    void generateBuildings() {
        buildings.clear();
        int x = 0;

        for (int i = 0; i < kBuildingCount; ++i) {
            int remaining = kScreenWidth - x;
            int segmentsLeft = kBuildingCount - i;
            int minWidth = 82;
            int maxWidth = min(132, remaining - (segmentsLeft - 1) * minWidth);
            maxWidth = max(minWidth, maxWidth);
            int width = (i == kBuildingCount - 1) ? remaining : (minWidth + rand() % (maxWidth - minWidth + 1));

            int height = 170 + rand() % 270;
            RECT rect = {x, kGroundY - height, x + width, kGroundY};
            COLORREF color = RGB(55 + rand() % 90, 55 + rand() % 90, 80 + rand() % 80);
            buildings.push_back({rect, color});
            x += width;
        }
    }

    // Coloca a los jugadores sobre edificios separados entre si.
    // Jugador 1 aparece del lado izquierdo y jugador 2 del lado derecho.
    void placePlayers() {
        int leftIndex = 1 + rand() % max(1, kBuildingCount / 3);
        int rightIndex = kBuildingCount - 2 - rand() % max(1, kBuildingCount / 3);
        rightIndex = max(rightIndex, leftIndex + 2);
        rightIndex = min(rightIndex, kBuildingCount - 2);

        players[0].pos = getPlayerSpawn(leftIndex);
        players[0].angle = 45.0f;
        players[0].power = 34.0f;
        players[0].health = 100;
        players[0].alive = true;
        players[0].damageFlashTimer = 0;
        players[0].damageTextTimer = 0;
        players[0].lastDamageTaken = 0;

        players[1].pos = getPlayerSpawn(rightIndex);
        players[1].angle = 135.0f;
        players[1].power = 34.0f;
        players[1].health = 100;
        players[1].alive = true;
        players[1].damageFlashTimer = 0;
        players[1].damageTextTimer = 0;
        players[1].lastDamageTaken = 0;
    }

    // Reduce con el tiempo los efectos visuales de dano.
    void updateDamageEffects() {
        for (int i = 0; i < 2; ++i) {
            if (players[i].damageFlashTimer > 0) {
                players[i].damageFlashTimer--;
            }
            if (players[i].damageTextTimer > 0) {
                players[i].damageTextTimer--;
            }
        }
    }

    // Calcula la posicion exacta donde debe aparecer el jugador sobre un edificio.
    Vec2 getPlayerSpawn(int buildingIndex) const {
        const RECT& b = buildings[buildingIndex].rect;
        Vec2 pos;
        pos.x = (b.left + b.right) * 0.5f;
        pos.y = static_cast<float>(b.top - kPlayerRadius - 4);
        return pos;
    }

    // Desactiva todos los obstaculos emergentes.
    void resetObstacles() {
        for (int i = 0; i < kObstacleCount; ++i) {
            obstacles[i].active = false;
            obstacles[i].buildingIndex = -1;
            obstacles[i].height = 0;
            SetRect(&obstacles[i].baseRect, 0, 0, 0, 0);
            SetRect(&obstacles[i].activeRect, 0, 0, 0, 0);
        }
    }

    // Activa obstaculos en edificios aleatorios, evitando que salgan demasiado cerca
    // de los jugadores para no volver injusto el comienzo del turno.
    void activateRandomObstacles() {
        resetObstacles();
        vector<int> options;

        for (int i = 1; i < static_cast<int>(buildings.size()) - 1; ++i) {
            if (distanceToPlayersFromBuilding(i) > 70.0f) {
                options.push_back(i);
            }
        }

        if (options.empty()) {
            return;
        }

        for (int i = 0; i < kObstacleCount && !options.empty(); ++i) {
            int pick = rand() % static_cast<int>(options.size());
            int index = options[pick];
            options.erase(options.begin() + pick);

            const RECT& b = buildings[index].rect;
            int buildingWidth = static_cast<int>(b.right - b.left);
            int width = min(24, max(16, buildingWidth / 4));
            int height = 90 + rand() % 120;
            int centerX = b.left + (b.right - b.left) / 2;

            obstacles[i].buildingIndex = index;
            obstacles[i].height = height;
            obstacles[i].active = true;
            obstacles[i].baseRect = {centerX - width / 2, b.top - 4, centerX + width / 2, b.top};
            obstacles[i].activeRect = {centerX - width / 2, b.top - height, centerX + width / 2, b.top};
        }
    }

    // Devuelve que tan cerca queda un edificio respecto a cualquiera de los jugadores.
    float distanceToPlayersFromBuilding(int index) const {
        float cx = (buildings[index].rect.left + buildings[index].rect.right) * 0.5f;
        return min(fabs(players[0].pos.x - cx), fabs(players[1].pos.x - cx));
    }

    // Maneja el ciclo de los obstaculos: aparecen cada cierto tiempo y luego desaparecen.
    void updateObstacleCycle(DWORD now) {
        DWORD elapsed = now - obstacleCycleStart;
        DWORD cycleLength = 13000;
        DWORD activeStart = 10000;

        if (elapsed >= cycleLength) {
            obstacleCycleStart = now;
            resetObstacles();
            return;
        }

        if (elapsed >= activeStart && !obstacles[0].active && !obstacles[1].active) {
            activateRandomObstacles();
            if (state == STATE_PLAYING) {
                message = "Obstaculos emergentes activos por 3 segundos.";
            }
            return;
        }

        if (elapsed < activeStart && (obstacles[0].active || obstacles[1].active)) {
            resetObstacles();
        }
    }

    // Convierte angulo + potencia en una velocidad real del proyectil.
    // Esta es una parte importante porque transforma la decision del jugador en movimiento.
    void fireProjectile() {
        Player& p = players[currentPlayer];
        if (!p.alive) {
            return;
        }

        float radians = p.angle * 3.14159265f / 180.0f;
        float dirX = cosf(radians);
        float dirY = -sinf(radians);

        projectile.pos.x = p.pos.x + dirX * 26.0f;
        projectile.pos.y = p.pos.y + dirY * 26.0f;
        projectile.vel.x = dirX * p.power;
        projectile.vel.y = dirY * p.power;
        projectile.active = true;

        message = "Banana lanzada.";
    }

    // Parte mas importante del juego junto con la deteccion de impactos.
    // Aqui se aplica la gravedad, se mueve la banana y se revisan colisiones.
    void simulateProjectile(HWND hwnd) {
        const float dt = 0.033f;
        const float gravity = 34.0f;

        for (int step = 0; step < 2 && projectile.active; ++step) {
            projectile.vel.y += gravity * dt;
            projectile.pos.x += projectile.vel.x * dt * 10.0f;
            projectile.pos.y += projectile.vel.y * dt * 10.0f;
            projectile.vel.x += viento * dt;            // MEJORA LIBRE <------------------------------------------------

            if (checkProjectileHitPlayer()) {
                projectile.active = false;
                return;
            }

            if (checkProjectileHitWorld()) {
                projectile.active = false;
                switchTurnAfterShot();
                return;
            }

            if (projectile.pos.x < -30.0f || projectile.pos.x > kScreenWidth + 30.0f ||
                projectile.pos.y > kScreenHeight + 40.0f || projectile.pos.y < -80.0f) {
                projectile.active = false;
                message = "La banana salio del escenario.";
                switchTurnAfterShot();
                return;
            }
        }

        InvalidateRect(hwnd, NULL, FALSE);
    }

    // Detecta si la banana golpeo a un jugador.
    // La deteccion se hace comparando la distancia entre el centro del proyectil
    // y el centro del jugador. Si esa distancia entra dentro del radio permitido,
    // entonces se considera un impacto.
    bool checkProjectileHitPlayer() {
        for (int i = 0; i < 2; ++i) {
            if (!players[i].alive) {
                continue;
            }

            float dx = projectile.pos.x - players[i].pos.x;
            float dy = projectile.pos.y - players[i].pos.y;
            float radius = static_cast<float>(kPlayerRadius + 8);
            // Si la distancia al cuadrado es menor o igual al radio al cuadrado,
            // hubo acierto. Se usa al cuadrado para evitar una raiz cuadrada.
            if (dx * dx + dy * dy <= radius * radius) {
                int damage = (i == currentPlayer) ? 35 : 50;
                viento = (rand() % 31 - 15); // entre -15 y 15                  // MEJORA LIBRE  <------------------------------------------------------------
                players[i].lastDamageTaken = damage;
                players[i].damageFlashTimer = 16;
                players[i].damageTextTimer = 42;
                players[i].health = max(0, players[i].health - damage);
                if (players[i].health == 0) {
                    players[i].alive = false;
                    state = STATE_ROUND_OVER;
                    roundOverAt = GetTickCount();
                    message = string("Jugador ") + (i == 0 ? "2" : "1") + " gana la partida. ENTER para reiniciar.";
                } else {
                    message = string("Impacto al Jugador ") + (i == 0 ? "1" : "2") + ".";
                }

                if (state == STATE_PLAYING) {
                    switchTurnAfterShot();
                }
                return true;
            }
        }
        return false;
    }

    // Detecta si el proyectil choco contra el escenario:
    // un edificio o un obstaculo emergente.
    bool checkProjectileHitWorld() {
        POINT pt = {static_cast<LONG>(projectile.pos.x), static_cast<LONG>(projectile.pos.y)};

        for (size_t i = 0; i < buildings.size(); ++i) {
            if (PtInRect(&buildings[i].rect, pt)) {
                message = "La banana golpeo un edificio.";
                return true;
            }
        }

        for (int i = 0; i < kObstacleCount; ++i) {
            if (obstacles[i].active && PtInRect(&obstacles[i].activeRect, pt)) {
                message = "La banana choco con un obstaculo emergente.";
                return true;
            }
        }

        return false;
    }

    // Alterna el turno entre jugador 1 y jugador 2.
    void switchTurnAfterShot() {
        if (state != STATE_PLAYING) {
            return;
        }

        currentPlayer = 1 - currentPlayer;
        message += string(" Turno del Jugador ") + (currentPlayer == 0 ? "1." : "2.");
    }

    // Dibuja el cielo, la luna, las estrellas y el suelo.
    void drawBackground(HDC hdc, RECT clientRect) {
        for (int y = 0; y < clientRect.bottom; ++y) {
            int r = 16 + min(y / 25, 20);
            int g = 28 + min(y / 12, 35);
            int b = 70 + min(y / 3, 120);
            HPEN pen = CreatePen(PS_SOLID, 1, RGB(r, g, b));
            HGDIOBJ oldPen = SelectObject(hdc, pen);
            MoveToEx(hdc, 0, y, NULL);
            LineTo(hdc, clientRect.right, y);
            SelectObject(hdc, oldPen);
            DeleteObject(pen);
        }

        drawMoon(hdc, 1040, 90);
        drawStars(hdc);
        fillRect(hdc, {0, kGroundY, clientRect.right, clientRect.bottom}, RGB(35, 35, 38));
    }

    void drawMoon(HDC hdc, int cx, int cy) {
        drawEllipse(hdc, {cx - 40, cy - 40, cx + 40, cy + 40}, RGB(243, 235, 179), RGB(210, 195, 140));
        drawEllipse(hdc, {cx - 18, cy - 38, cx + 24, cy + 6}, RGB(228, 220, 160), RGB(228, 220, 160));
    }

    void drawStars(HDC hdc) {
        static const POINT stars[] = {
            {90, 80}, {220, 120}, {310, 70}, {430, 140}, {520, 50}, {615, 95},
            {760, 72}, {890, 145}, {980, 58}, {1130, 130}, {1180, 85}
        };

        for (POINT star : stars) {
            fillRect(hdc, {star.x - 1, star.y - 1, star.x + 2, star.y + 2}, RGB(250, 250, 220));
        }
    }

    // Dibuja todos los edificios del escenario.
    void drawBuildings(HDC hdc) {
        for (size_t i = 0; i < buildings.size(); ++i) {
            const RECT& b = buildings[i].rect;
            fillRect(hdc, b, buildings[i].color);
            frameRectColor(hdc, b, RGB(35, 35, 40));

            for (int y = b.top + 14; y < b.bottom - 16; y += 28) {
                for (int x = b.left + 10; x < b.right - 12; x += 20) {
                    COLORREF wColor = ((x + y + static_cast<int>(i) * 13) % 3 == 0)
                        ? RGB(247, 216, 112)
                        : RGB(74, 96, 120);
                    fillRect(hdc, {x, y, x + 10, y + 14}, wColor);
                }
            }
        }
    }

    // Dibuja los obstaculos que aparecen temporalmente.
    void drawObstacles(HDC hdc) {
        for (int i = 0; i < kObstacleCount; ++i) {
            if (!obstacles[i].active) {
                continue;
            }

            fillRect(hdc, obstacles[i].activeRect, RGB(189, 62, 62));
            frameRectColor(hdc, obstacles[i].activeRect, RGB(120, 30, 30));
            fillRect(hdc, {obstacles[i].activeRect.left - 6, obstacles[i].activeRect.top - 10,
                           obstacles[i].activeRect.right + 6, obstacles[i].activeRect.top},
                     RGB(230, 190, 70));
        }
    }

    // Dibuja a los dos jugadores y sus efectos visuales.
    void drawPlayers(HDC hdc) {
        for (int i = 0; i < 2; ++i) {
            if (!players[i].alive) {
                continue;
            }

            bool flashing = players[i].damageFlashTimer > 0;
            COLORREF fur = flashing
                ? RGB(232, 72, 72)
                : (i == 0 ? RGB(88, 168, 94) : RGB(176, 114, 58));
            COLORREF darkFur = flashing
                ? RGB(150, 24, 24)
                : (i == 0 ? RGB(45, 92, 49) : RGB(101, 60, 28));
            COLORREF chest = RGB(214, 186, 145);
            int x = static_cast<int>(players[i].pos.x);
            int y = static_cast<int>(players[i].pos.y);

            drawEllipse(hdc, {x - 22, y - 8, x + 22, y + 28}, fur, RGB(20, 20, 20));
            drawEllipse(hdc, {x - 14, y - 22, x + 14, y + 2}, fur, RGB(20, 20, 20));
            drawEllipse(hdc, {x - 10, y - 4, x + 10, y + 18}, chest, darkFur);

            drawEllipse(hdc, {x - 30, y + 2, x - 10, y + 18}, fur, RGB(20, 20, 20));
            drawEllipse(hdc, {x + 10, y + 2, x + 30, y + 18}, fur, RGB(20, 20, 20));
            drawEllipse(hdc, {x - 28, y + 14, x - 12, y + 34}, darkFur, RGB(20, 20, 20));
            drawEllipse(hdc, {x + 12, y + 14, x + 28, y + 34}, darkFur, RGB(20, 20, 20));

            drawEllipse(hdc, {x - 18, y + 20, x - 2, y + 42}, darkFur, RGB(20, 20, 20));
            drawEllipse(hdc, {x + 2, y + 20, x + 18, y + 42}, darkFur, RGB(20, 20, 20));
            fillRect(hdc, {x - 18, y + 36, x - 6, y + 42}, RGB(35, 35, 35));
            fillRect(hdc, {x + 6, y + 36, x + 18, y + 42}, RGB(35, 35, 35));

            drawEllipse(hdc, {x - 9, y - 10, x + 9, y + 4}, chest, darkFur);
            fillRect(hdc, {x - 7, y - 11, x - 3, y - 7}, RGB(20, 20, 20));
            fillRect(hdc, {x + 3, y - 11, x + 7, y - 7}, RGB(20, 20, 20));
            fillRect(hdc, {x - 3, y - 4, x + 3, y - 1}, RGB(90, 60, 45));
            drawAimLine(hdc, players[i], i == currentPlayer && state == STATE_PLAYING && !projectile.active);
            drawDamageText(hdc, players[i]);
        }
    }

    // Muestra el dano recibido flotando por encima del jugador.
    void drawDamageText(HDC hdc, const Player& player) {
        if (player.damageTextTimer <= 0 || player.lastDamageTaken <= 0) {
            return;
        }

        int rise = (42 - player.damageTextTimer) * 2;
        int x = static_cast<int>(player.pos.x) - 18;
        int y = static_cast<int>(player.pos.y) - 58 - rise;
        string text = "-" + to_string(player.lastDamageTaken);

        HFONT font = CreateFontA(24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, VARIABLE_PITCH, "Segoe UI");
        HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, font));
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(255, 86, 86));
        TextOutA(hdc, x, y, text.c_str(), static_cast<int>(text.size()));
        SelectObject(hdc, oldFont);
        DeleteObject(font);
    }

    // Dibuja la linea de apuntado.
    // Su longitud varia segun la potencia y su inclinacion segun el angulo.
    void drawAimLine(HDC hdc, const Player& player, bool highlight) {
        float rad = player.angle * 3.14159265f / 180.0f;
        int x1 = static_cast<int>(player.pos.x);
        int y1 = static_cast<int>(player.pos.y);
        float length = 26.0f + ((player.power - 12.0f) / (65.0f - 12.0f)) * 54.0f;
        int x2 = static_cast<int>(player.pos.x + cosf(rad) * length);
        int y2 = static_cast<int>(player.pos.y - sinf(rad) * length);
        COLORREF color = highlight ? RGB(255, 240, 120) : RGB(180, 180, 180);
        HPEN pen = CreatePen(PS_SOLID, highlight ? 3 : 2, color);
        HGDIOBJ oldPen = SelectObject(hdc, pen);
        MoveToEx(hdc, x1, y1, NULL);
        LineTo(hdc, x2, y2);
        SelectObject(hdc, oldPen);
        DeleteObject(pen);
    }

    // Dibuja la banana usando un sprite pixelado hecho con caracteres.
    void drawProjectile(HDC hdc) {
        if (!projectile.active) {
            return;
        }

        int x = static_cast<int>(projectile.pos.x);
        int y = static_cast<int>(projectile.pos.y);
        const int pixel = 3;
        const int rows = 12;
        const int cols = 15;
        const char* sprite[rows] = {
            "..K............",
            "..BKK..........",
            ".KYYKK.........",
            ".KYLYYK........",
            "KYYLLYK........",
            "KYYYLLYKK......",
            ".KYYYLLYYKKKK..",
            ".KYYYYLLLYYYYK.",
            "..KYYYYLLYYYYK.",
            "...KKYYYLLYYKK.",
            ".....KKYYYYKK..",
            ".......KKKK...."
        };

        int offsetX = x - (cols * pixel) / 2;
        int offsetY = y - (rows * pixel) / 2;
        bool flip = projectile.vel.x < 0.0f;

        for (int row = 0; row < rows; ++row) {
            for (int col = 0; col < cols; ++col) {
                int sampleCol = flip ? (cols - 1 - col) : col;
                char cell = sprite[row][sampleCol];
                if (cell == '.') {
                    continue;
                }

                COLORREF color = RGB(0, 0, 0);
                if (cell == 'B') color = RGB(169, 118, 22);
                if (cell == 'Y') color = RGB(252, 200, 20);
                if (cell == 'L') color = RGB(255, 236, 140);

                RECT block = {
                    offsetX + col * pixel,
                    offsetY + row * pixel,
                    offsetX + (col + 1) * pixel,
                    offsetY + (row + 1) * pixel
                };
                fillRect(hdc, block, color);
            }
        }
    }



    
    // HUD = Heads-Up Display.
    // Es la barra superior que muestra vida, angulo, potencia y mensajes.
    void drawHud(HDC hdc, RECT clientRect) {
        RECT hud = {0, 0, clientRect.right, kHudHeight};
        fillRect(hdc, hud, RGB(18, 22, 34));
        frameRectColor(hdc, hud, RGB(50, 60, 85));

        HFONT titleFont = CreateFontA(28, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, VARIABLE_PITCH, "Trebuchet MS");
        HFONT textFont = CreateFontA(18, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                     DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS,
                                     CLEARTYPE_QUALITY, VARIABLE_PITCH, "Segoe UI");
        HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, titleFont));

        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(255, 255, 255));
        TextOutA(hdc, 18, 12, "GORILA.BAS PVP - C++", 22);

        SelectObject(hdc, textFont);

        string p1 = "Jugador 1 - Vida: " + to_string(players[0].health) +
                    "  Angulo: " + to_string(static_cast<int>(players[0].angle)) +
                    "  Potencia: " + to_string(static_cast<int>(players[0].power));
        string p2 = "Jugador 2 - Vida: " + to_string(players[1].health) +
                    "  Angulo: " + to_string(static_cast<int>(players[1].angle)) +
                    "  Potencia: " + to_string(static_cast<int>(players[1].power));
        string controls = "Controles: A/D o flechas ajustan angulo, W/S o arriba/abajo potencia, ESPACIO dispara, R reinicia, ESC sale";
        string wind;                                        // MEJORA LIBRE <-------------------------------------------------------------
        if (viento < 0) {
            wind = "Viento: Izquierda";
        }else if(viento > 0) {
            wind = "Viento: Derecha";
        } else {
            wind = "Viento: nada";
        }

        
        SetTextColor(hdc, RGB(180, 255, 180));
        TextOutA(hdc, 18, 48, p1.c_str(), static_cast<int>(p1.size()));
        SetTextColor(hdc, RGB(255, 205, 150));
        TextOutA(hdc, 650, 48, p2.c_str(), static_cast<int>(p2.size()));
        SetTextColor(hdc, RGB(220, 220, 230));
        TextOutA(hdc, 18, 76, controls.c_str(), static_cast<int>(controls.size()));
        TextOutA(hdc, 400, 48, wind.c_str(), static_cast<int>(wind.size()));                // MEJORA LIBRE <--------------------------------------------------------------
        SetTextColor(hdc, RGB(255, 235, 120));
        TextOutA(hdc, 420, 14, message.c_str(), static_cast<int>(message.size()));

        SelectObject(hdc, oldFont);
        DeleteObject(titleFont);
        DeleteObject(textFont);

       const TCHAR* flecha;

        if (viento < 0) {
            flecha = TEXT("<--------");
        } else if(viento > 0) {
            flecha = TEXT("-------->");
        } else {
            flecha = TEXT("");
        }

        TextOut(hdc, 600, 100, flecha, lstrlen(flecha));
        TextOut(hdc, 620, 130, flecha, lstrlen(flecha));
        TextOut(hdc, 580, 150, flecha, lstrlen(flecha));
        TextOut(hdc, 700, 200, flecha, lstrlen(flecha));
        TextOut(hdc, 500, 100, flecha, lstrlen(flecha));
        TextOut(hdc, 450, 147, flecha, lstrlen(flecha));
                
                /*for (int i = 0; i < kObstacleCount; ++i) {
            if (!obstacles[i].active) {
                continue;
            }

            fillRect(hdc, obstacles[i].activeRect, RGB(189, 62, 62));
            frameRectColor(hdc, obstacles[i].activeRect, RGB(120, 30, 30));
            fillRect(hdc, {obstacles[i].activeRect.left - 6, obstacles[i].activeRect.top - 10,
                           obstacles[i].activeRect.right + 6, obstacles[i].activeRect.top},
                     RGB(230, 190, 70));
        }*/
            
       
    }

    // Overlay = panel superpuesto.
    // Se usa en el menu inicial y al terminar la ronda.
    void drawOverlay(HDC hdc, RECT clientRect) {
        if (state == STATE_PLAYING) {
            return;
        }

        RECT panel = {220, 180, clientRect.right - 220, clientRect.bottom - 150};
        fillRect(hdc, panel, RGB(252, 247, 232));
        frameRectColor(hdc, panel, RGB(125, 98, 58));

        HFONT titleFont = CreateFontA(34, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, VARIABLE_PITCH, "Trebuchet MS");
        HFONT textFont = CreateFontA(22, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                     DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS,
                                     CLEARTYPE_QUALITY, VARIABLE_PITCH, "Segoe UI");
        HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, titleFont));

        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(40, 40, 40));

        string title = (state == STATE_MENU) ? "Gorila Bas PVP" : "Fin de la Ronda";
        TextOutA(hdc, panel.left + 42, panel.top + 34, title.c_str(), static_cast<int>(title.size()));

        SelectObject(hdc, textFont);

        string line1;
        string line2;
        string line3 = "El juego valida turnos, limita angulo y potencia, y evita estados invalidos.";

        if (state == STATE_MENU) {
            line1 = "Dos jugadores sobre edificios se lanzan bananas con fisica realista.";
            line2 = "Cada 10 segundos aparecen obstaculos durante 3 segundos para cambiar los tiros.";
        } else {
            line1 = message;
            line2 = "Presiona ENTER para jugar otra partida o R para reiniciar de inmediato.";
        }

        TextOutA(hdc, panel.left + 42, panel.top + 112, line1.c_str(), static_cast<int>(line1.size()));
        TextOutA(hdc, panel.left + 42, panel.top + 150, line2.c_str(), static_cast<int>(line2.size()));
        TextOutA(hdc, panel.left + 42, panel.top + 220, line3.c_str(), static_cast<int>(line3.size()));
        TextOutA(hdc, panel.left + 42, panel.top + 278,
                 "ENTER comienza. El jugador activo ajusta su tiro y luego dispara con ESPACIO.", 79);

        SelectObject(hdc, oldFont);
        DeleteObject(titleFont);
        DeleteObject(textFont);
    }

    // Funcion auxiliar para pintar rectangulos de un color solido.
    static void fillRect(HDC hdc, RECT rect, COLORREF color) {
        HBRUSH brush = CreateSolidBrush(color);
        FillRect(hdc, &rect, brush);
        DeleteObject(brush);
    }

    // Funcion auxiliar para dibujar el borde de un rectangulo.
    static void frameRectColor(HDC hdc, RECT rect, COLORREF color) {
        HPEN pen = CreatePen(PS_SOLID, 1, color);
        HGDIOBJ oldPen = SelectObject(hdc, pen);
        HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, rect.left, rect.top, rect.right, rect.bottom);
        SelectObject(hdc, oldPen);
        SelectObject(hdc, oldBrush);
        DeleteObject(pen);
    }

    // Funcion auxiliar para dibujar elipses, usada mucho en el cuerpo de los jugadores.
    static void drawEllipse(HDC hdc, RECT rect, COLORREF fill, COLORREF line) {
        HBRUSH brush = CreateSolidBrush(fill);
        HPEN pen = CreatePen(PS_SOLID, 1, line);
        HGDIOBJ oldBrush = SelectObject(hdc, brush);
        HGDIOBJ oldPen = SelectObject(hdc, pen);
        Ellipse(hdc, rect.left, rect.top, rect.right, rect.bottom);
        SelectObject(hdc, oldBrush);
        SelectObject(hdc, oldPen);
        DeleteObject(brush);
        DeleteObject(pen);
    }
};

GorillaGame g_game;

// WindowProc = "procedimiento de ventana".
// Es el punto de contacto entre Windows y nuestro juego.
// Aqui llegan eventos como teclado, temporizador, dibujo y cierre.
LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE:
            // Se actualiza cada 16 ms aproximadamente (unas 60 veces por segundo).
            SetTimer(hwnd, 1, 16, NULL);
            return 0;

        case WM_TIMER:
            g_game.update(hwnd);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                DestroyWindow(hwnd);
                return 0;
            }
            g_game.onKeyDown(wParam);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;

        case WM_KEYUP:
            g_game.onKeyUp(wParam);
            return 0;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rect;
            GetClientRect(hwnd, &rect);
            g_game.draw(hdc, rect);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DESTROY:
            KillTimer(hwnd, 1);
            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProc(hwnd, msg, wParam, lParam);
}

// WinMain es la funcion principal de un programa grafico de Windows.
// Aqui se crea la ventana, se la muestra y luego se entra al bucle principal.
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
    const char kClassName[] = "GorilaBasPvpWindow";

    WNDCLASSA wc = {};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = kClassName;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);

    if (!RegisterClassA(&wc)) {
        MessageBoxA(NULL, "No se pudo registrar la ventana del juego.", "Error", MB_ICONERROR);
        return 0;
    }

    RECT desired = {0, 0, GorillaGame::kScreenWidth, GorillaGame::kScreenHeight};
    AdjustWindowRect(&desired, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);

    HWND hwnd = CreateWindowExA(
        0,
        kClassName,
        "Gorila Bas PVP - C++",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        desired.right - desired.left,
        desired.bottom - desired.top,
        NULL,
        NULL,
        hInstance,
        NULL
    );

    if (!hwnd) {
        MessageBoxA(NULL, "No se pudo crear la ventana del juego.", "Error", MB_ICONERROR);
        return 0;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg = {};
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return 0;
}


