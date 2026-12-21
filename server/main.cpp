#include <iostream>
#include <string>
#include <thread>
#include <mutex>
#include <vector>
#include <cmath>
#include <random>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <sstream>

#pragma comment(lib, "ws2_32.lib")

const int PORT = 8080;
const int FINISH = 1000;

struct Racer {
    std::string name;
    double pos = 0;
    double speed = 0;
    double maxSpeed;
    double accuracy;
    bool isBot;
};

struct GameState {
    Racer player;
    Racer bot;
    double marker = 0;
    int difficulty = 2;
    int markerDir = 1;
    bool running = false;
    std::mutex mtx;
};

GameState game;
std::vector<SOCKET> clients;
std::mutex clientsMtx;

#include <wincrypt.h>
#pragma comment(lib, "crypt32.lib")
std::string computeAcceptKey(const std::string& key) {
    const auto input = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    BYTE digest[20];
    DWORD size = sizeof digest;
    if (!CryptHashCertificate(0, CALG_SHA1, 0, (const BYTE*)input.data(),
        (DWORD)input.size(), digest, &size)) return {};
    char output[32];
    DWORD len = sizeof output;
    if (!CryptBinaryToStringA(digest, size, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF,
        output, &len)) return {};
    return output;
}

bool performHandshake(SOCKET client) {
    char buffer[4096];
    int received = recv(client, buffer, sizeof(buffer) - 1, 0);
    if (received <= 0) return false;
    buffer[received] = '\0';

    std::string request(buffer);
    if (request.find("Upgrade: websocket") == std::string::npos) return false;

    // Извлекаем Sec-WebSocket-Key
    size_t keyStart = request.find("Sec-WebSocket-Key: ");
    if (keyStart == std::string::npos) return false;
    keyStart += 19;
    size_t keyEnd = request.find("\r\n", keyStart);
    std::string key = request.substr(keyStart, keyEnd - keyStart);

    auto acceptKey = computeAcceptKey(key);
    if (acceptKey.empty()) return false;
    std::string response =
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Accept: " + acceptKey + "\r\n\r\n";

    send(client, response.c_str(), response.length(), 0);
    return true;
}

// Отправка WebSocket фрейма
void sendWebSocket(SOCKET client, const std::string& msg) {
    std::vector<unsigned char> frame;
    frame.push_back(0x81); // текст

    size_t len = msg.length();
    if (len < 126) {
        frame.push_back((unsigned char)len);
    }
    else if (len < 65536) {
        frame.push_back(126);
        frame.push_back((len >> 8) & 0xFF);
        frame.push_back(len & 0xFF);
    }

    frame.insert(frame.end(), msg.begin(), msg.end());
    send(client, (char*)frame.data(), frame.size(), 0);
}

// Настройка сложности
void setDifficulty(int level) {
    game.difficulty = level;
    switch (level) {
    case 1: game.bot.maxSpeed = 1.8; game.bot.accuracy = 0.40; game.bot.name = "BOT [Easy]"; break;
    case 2: game.bot.maxSpeed = 2.8; game.bot.accuracy = 0.65; game.bot.name = "BOT [Medium]"; break;
    case 3: game.bot.maxSpeed = 3.8; game.bot.accuracy = 0.85; game.bot.name = "BOT [Hard]"; break;
    case 4: game.bot.maxSpeed = 4.8; game.bot.accuracy = 0.98; game.bot.name = "BOT [Insane]"; break;
    }
}

void resetGame(int difficulty) {
    std::lock_guard<std::mutex> lock(game.mtx);
    game.player = { "PLAYER", 0, 0, 5.0, 1.0, false };
    game.bot = { "BOT", 0, 0, 2.8, 0.65, true };
    setDifficulty(difficulty);
    game.marker = 0;
    game.markerDir = 1;
    game.running = true;
}

// Игровой цикл
void gameLoop() {
    std::mt19937 rng(std::random_device{}());
    std::uniform_real_distribution<> dist(0.0, 1.0);

    while (true) {
        {
            std::lock_guard<std::mutex> lock(game.mtx);
            if (game.running) {

                // Двигаем маркер
                game.marker += game.markerDir * 0.4;
                if (game.marker >= 20) { game.marker = 20; game.markerDir = -1; }
                if (game.marker <= 0) { game.marker = 0;  game.markerDir = 1; }

                // Бот принимает решение
                if (dist(rng) < game.bot.accuracy * 0.05) {
                    game.bot.speed = game.bot.maxSpeed * 1.1;
                }

                // Обновление позиций
                game.player.pos += game.player.speed;
                game.bot.pos += game.bot.speed;
                game.player.speed *= 0.97;
                game.bot.speed *= 0.97;

                // Проверка финиша
                if (game.player.pos >= FINISH || game.bot.pos >= FINISH) {
                    game.running = false;
                }

                // Отправка состояния клиентам
                std::ostringstream json;
                json << "{\"type\":\"state\","
                    << "\"playerPos\":" << game.player.pos << ","
                    << "\"botPos\":" << game.bot.pos << ","
                    << "\"marker\":" << game.marker << ","
                    << "\"difficulty\":" << game.difficulty << ","
                    << "\"running\":" << (game.running ? "true" : "false") << ","
                    << "\"winner\":\"" << (game.player.pos >= game.bot.pos ? "player" : "bot") << "\"}";

                std::string msg = json.str();
                std::lock_guard<std::mutex> cLock(clientsMtx);
                for (SOCKET c : clients) {
                    sendWebSocket(c, msg);
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }
}

// Обработка клиента
void handleClient(SOCKET client) {
    if (!performHandshake(client)) {
        closesocket(client);
        return;
    }

    {
        std::lock_guard<std::mutex> lock(clientsMtx);
        clients.push_back(client);
    }

    char buffer[1024];
    while (true) {
        int received = recv(client, buffer, sizeof(buffer), 0);
        if (received <= 0) break;

        // Парсинг WebSocket фрейма (упрощённо)
        if (received > 6) {
            unsigned char* data = (unsigned char*)buffer;
            size_t payloadLen = data[1] & 0x7F;
            size_t offset = 2;
            if (payloadLen == 126) {
                payloadLen = (data[2] << 8) | data[3];
                offset = 4;
            }

            if ((data[0] & 15) == 8 || payloadLen + offset + 4 > received) break;
            // Маска (4 байта)
            unsigned char mask[4];
            for (int i = 0; i < 4; i++) mask[i] = data[offset + i];
            offset += 4;

            // Декодирование
            std::string msg;
            for (size_t i = 0; i < payloadLen; i++) {
                msg += (char)(data[offset + i] ^ mask[i % 4]);
            }

            // Обработка команд
            const auto pos = msg.find("\"difficulty\":");
            if (pos != std::string::npos && pos + 13 < msg.size()) {
                int diff = msg[pos + 13] - '0';
                if (diff < 1 || diff > 4) continue;
                if (msg.find("\"start\"") != std::string::npos) {
                    resetGame(diff);
                }
                else {
                    std::lock_guard<std::mutex> lock(game.mtx);
                    if (game.running) {
                        double ratio = game.bot.speed / game.bot.maxSpeed;
                        setDifficulty(diff);
                        game.bot.speed = ratio * game.bot.maxSpeed;
                    }
                }
            }
            else if (msg.find("\"press\"") != std::string::npos) {
                std::lock_guard<std::mutex> lock(game.mtx);
                if (game.running) {
                    if (game.marker >= 8 && game.marker <= 12) {
                        game.player.speed = game.player.maxSpeed * 1.3;
                    }
                    else if (game.marker >= 6 && game.marker <= 14) {
                        game.player.speed = game.player.maxSpeed * 0.8;
                    }
                    else {
                        game.player.speed = game.player.maxSpeed * 0.2;
                    }
                }
            }
        }
    }

    {
        std::lock_guard<std::mutex> lock(clientsMtx);
        clients.erase(std::remove(clients.begin(), clients.end(), client), clients.end());
    }
    closesocket(client);
}

int main() {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::cerr << "WSAStartup failed\n";
        return 1;
    }

    SOCKET server = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(PORT);

    bind(server, (sockaddr*)&addr, sizeof(addr));
    listen(server, 5);

    std::cout << "Server started on ws://localhost:" << PORT << "\n";

    // Запуск игрового цикла
    std::thread gameThread(gameLoop);
    gameThread.detach();

    // Приём клиентов
    while (true) {
        SOCKET client = accept(server, nullptr, nullptr);
        if (client != INVALID_SOCKET) {
            std::cout << "Client connected\n";
            std::thread(handleClient, client).detach();
        }
    }

    closesocket(server);
    WSACleanup();
    return 0;
}