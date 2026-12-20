#include <iostream>
#include <string>
#include <thread>
#include <mutex>
#include <chrono>
#include <vector>
#include <WinSock2.h>
#include <WS2tcpip.h>
#include <atomic>
#include <sstream>
#pragma comment(lib, "Ws2_32.lib")

std::atomic<bool> running = true;
struct User
{
    std::string id;
    std::string nickname;
    std::string ip;
    std::chrono::steady_clock::time_point lastSeen;
};
std::vector<User> users;
std::mutex users_mutex;
std::mutex console_mutex;
void printMessage(const std::string& message)
{
    console_mutex.lock();

    std::cout << message << std::endl;

    console_mutex.unlock();
}
class Winsock
{
private:
    bool initialized_;

public:
    Winsock()
    {
        initialized_ = false;
    }

    ~Winsock()
    {
        if (initialized_)
        {
            WSACleanup();
        }
    }

    bool initialize()
    {
        WSADATA ws_data;

        if (WSAStartup(MAKEWORD(2, 2), &ws_data) != 0)
        {
            std::cout << "Ошибка инициализации сокетов" << std::endl;
            return false;
        }

        initialized_ = true;
        return true;
    }
};
class UdpSocket
{
private:
    SOCKET udp_socket_;

public:
    UdpSocket()
    {
        udp_socket_ = INVALID_SOCKET;
    }

    ~UdpSocket()
    {
        if (udp_socket_ != INVALID_SOCKET)
        {
            closesocket(udp_socket_);
        }
    }
    bool create()
    {
        udp_socket_ = socket(AF_INET, SOCK_DGRAM, 0);

        if (udp_socket_ == INVALID_SOCKET)
        {
            std::cout << "Ошибка создания сокета" << std::endl;
            return false;
        }

        return true;
    }
    bool bindSocket()
    {
        sockaddr_in socket_info;
        SecureZeroMemory(&socket_info, sizeof(socket_info));

        socket_info.sin_family = AF_INET;
        socket_info.sin_port = htons(49500);

        if (bind(udp_socket_, (sockaddr*)&socket_info, sizeof(socket_info)) != 0)
        {
            std::cout << "Ошибка привязки сокета:\n";
            return false;
        }

        return true;
    }

    int receive(char* buffer, int buffer_size, sockaddr_in& sender_info)
    {
        int sender_size = sizeof(sender_info);
        int result = recvfrom(udp_socket_,buffer,  buffer_size - 1,   0, (sockaddr*)&sender_info, &sender_size);
        if (result == SOCKET_ERROR)
        {
            return -1;
        }
        buffer[result] = '\0';
        return result;
    }
    int send(char* message, sockaddr_in& receiver_info)
    {
        int result = sendto(udp_socket_, message, strlen(message), 0,(sockaddr*)&receiver_info,sizeof(receiver_info));

        if (result == SOCKET_ERROR)
        {
            printMessage("Ошибка отправки UDP-пакета");
            return -1;
        }

        return result;
    }
    bool enableBroadcast()
    {
        bool broadcast = true;

        if (setsockopt(udp_socket_, SOL_SOCKET, SO_BROADCAST,(char*)&broadcast, sizeof(broadcast)) == SOCKET_ERROR)
        {
            std::cout << "Ошибка настройки широковещания" << std::endl;
            return false;
        }

        return true;
    }
    bool setTimeout()
    {
        int timeout = 1000;

        if (setsockopt(udp_socket_, SOL_SOCKET, SO_RCVTIMEO,(char*)&timeout, sizeof(timeout)) == SOCKET_ERROR)
        {
            std::cout << "Ошибка настройки тайм-аута" << std::endl;
            return false;
        }

        return true;
    }
    
};
class TcpServer
{
private:
    SOCKET server_socket_;

public:
    TcpServer()
    {
        server_socket_ = INVALID_SOCKET;
    }

    ~TcpServer()
    {
        if (server_socket_ != INVALID_SOCKET)
        {
            closesocket(server_socket_);
        }
    }

    bool create()
    {
        server_socket_ = socket(AF_INET, SOCK_STREAM, 0);

        if (server_socket_ == INVALID_SOCKET)
        {
            std::cout << "Ошибка создания TCP-сокета: " << WSAGetLastError() << std::endl;
            return false;
        }

        return true;
    }

    bool bindSocket()
    {
        sockaddr_in server_socket_info;
        SecureZeroMemory(&server_socket_info, sizeof(server_socket_info));

        server_socket_info.sin_family = AF_INET;
        server_socket_info.sin_port = htons(49500);

        if (bind(server_socket_, (sockaddr*)&server_socket_info, sizeof(server_socket_info)) != 0)
        {
            std::cout << "Ошибка привязки TCP-сокета:\n";
            return false;
        }

        return true;
    }

    bool listenSocket()
    {
        if (listen(server_socket_, SOMAXCONN) != 0)
        {
            std::cout << "Ошибка запуска прослушивания:\n ";
            return false;
        }

        return true;
    }
    bool acceptClient(SOCKET& client_socket)
    {
        sockaddr_in client_socket_info;
        SecureZeroMemory(&client_socket_info, sizeof(client_socket_info));

        int client_size = sizeof(client_socket_info);

        client_socket = accept(server_socket_, (sockaddr*)&client_socket_info, &client_size);

        if (client_socket == INVALID_SOCKET)
        {
            return false;
        }

        return true;
    }
    bool receiveMessage(SOCKET client_socket, std::string& message)
    {
        char symbol;

        DWORD timeout = 1000;

        if (setsockopt(client_socket, SOL_SOCKET, SO_RCVTIMEO,
            (char*)&timeout, sizeof(timeout)) == SOCKET_ERROR)
        {
            return false;
        }

        message.clear();

        while (running && message.size() < 1024)
        {
            int result = recv(client_socket, &symbol, 1, 0);

            if (result <= 0)
            {
                return false;
            }

            if (symbol == '\n')
            {
                return true;
            }

            message += symbol;
        }

        return false;
    }
   
    bool sendAck(SOCKET client_socket, std::string id, std::string nickname)
    {
        std::string message = "ITTOP|1|ACK|" + id + "|" + nickname + "|\n";

        int result = send(client_socket, &message[0], (int)message.size(), 0);

        if (result != (int)message.size())
        {
            printMessage("Ошибка отправки подтверждения");
            return false;
        }

        return true;
    }
    bool wakeUp()
    {
        SOCKET temp_socket = socket(AF_INET, SOCK_STREAM, 0);

        if (temp_socket == INVALID_SOCKET)
        {
            printMessage("Ошибка создания временного сокета");
            return false;
        }

        sockaddr_in server_socket_info;
        SecureZeroMemory(&server_socket_info, sizeof(server_socket_info));

        server_socket_info.sin_family = AF_INET;
        server_socket_info.sin_port = htons(49500);
        server_socket_info.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

        int result = connect(temp_socket, (sockaddr*)&server_socket_info, sizeof(server_socket_info));

        closesocket(temp_socket);

        if (result == SOCKET_ERROR)
        {
            printMessage("Ошибка подключения к собственному серверу");
            return false;
        }

        return true;
    }
    void closeClient(SOCKET& client_socket)
    {
        if (client_socket != INVALID_SOCKET)
        {
            closesocket(client_socket);
            client_socket = INVALID_SOCKET;
        }
    }
};
class TcpClient
{
private:
    SOCKET client_socket_;

public:
    TcpClient()
    {
        client_socket_ = INVALID_SOCKET;
    }

    ~TcpClient()
    {
        if (client_socket_ != INVALID_SOCKET)
        {
            closesocket(client_socket_);
        }
    }

    bool create()
    {
        client_socket_ = socket(AF_INET, SOCK_STREAM, 0);

        if (client_socket_ == INVALID_SOCKET)
        {
            printMessage("Ошибка создания клиентского сокета");
            return false;
        }

        return true;
    }

    bool connectTo(std::string ip)
    {
        sockaddr_in server_socket_info;
        SecureZeroMemory(&server_socket_info, sizeof(server_socket_info));

        server_socket_info.sin_family = AF_INET;
        server_socket_info.sin_port = htons(49500);

        if (inet_pton(AF_INET, ip.c_str(), &server_socket_info.sin_addr) != 1)
        {
            printMessage("Ошибка преобразования IP-адреса");
            return false;
        }

        if (connect(client_socket_, (sockaddr*)&server_socket_info, sizeof(server_socket_info)) != 0)
        {
            printMessage("Ошибка подключения к серверу: ");
            return false;
        }

        return true;
    }
    bool sendMessage(std::string id, std::string nickname, std::string text)
    {
        std::string message = "ITTOP|1|MSG|" + id + "|" + nickname + "|" + text + "\n";

        if (message.size() > 1024)
        {
            printMessage("Сообщение слишком длинное");
            return false;
        }

        int sent = 0;
        int size = (int)message.size();

        while (sent < size)
        {
            int result = send(client_socket_, message.c_str() + sent, size - sent, 0);

            if (result <= 0)
            {
                printMessage("Ошибка отправки сообщения");
                return false;
            }

            sent += result;
        }

        return true;
    }
    bool receiveAck(std::string receiver_id)
    {
        char symbol;
        std::string message;

        DWORD timeout = 3000;

        if (setsockopt(client_socket_, SOL_SOCKET, SO_RCVTIMEO,(char*)&timeout, sizeof(timeout)) == SOCKET_ERROR)
        {
            printMessage("Ошибка настройки тайм-аута");
            return false;
        }

        while (running && message.size() < 1024)
        {
            int result = recv(client_socket_, &symbol, 1, 0);

            if (result <= 0)
            {
                return false;
            }

            if (symbol == '\n')
            {
                std::string ack = "ITTOP|1|ACK|" + receiver_id + "|";

                if (message.find(ack) == 0 && message.size() > ack.size() + 1 && message.find('|', ack.size()) == message.size() - 1)
                {
                    return true;
                }

                return false;
            }

            message += symbol;
        }

        return false;
    }
};
void tcpListener(TcpServer& server, std::string id, std::string nickname)
{
    while (running)
    {
        SOCKET client_socket = INVALID_SOCKET;

        if (!server.acceptClient(client_socket))
        {
            printMessage("Ошибка подключения клиента");
            break;
        }

        if (running == false)
        {
            server.closeClient(client_socket);
            break;
        }

        std::string message;

        if (server.receiveMessage(client_socket, message))
        {
            std::string signature;
            std::string version;
            std::string type;
            std::string sender_id;
            std::string sender_nickname;
            std::string text;

            int field = 0;

            for (int i = 0; i < message.size(); i++)
            {
                if (message[i] == '|' && field < 5)
                {
                    field++;
                }
                else if (field == 0)
                {
                    signature += message[i];
                }
                else if (field == 1)
                {
                    version += message[i];
                }
                else if (field == 2)
                {
                    type += message[i];
                }
                else if (field == 3)
                {
                    sender_id += message[i];
                }
                else if (field == 4)
                {
                    sender_nickname += message[i];
                }
                else if (field == 5)
                {
                    text += message[i];
                }
            }

            if (signature == "ITTOP" && version == "1" && type == "MSG"&& field == 5 && !sender_id.empty() && !sender_nickname.empty() && !text.empty())
            {
                printMessage("\nЛичное сообщение от " + sender_nickname + " (" + sender_id + "): " + text);
                server.sendAck(client_socket, id, nickname);
            }
        }

        server.closeClient(client_socket);
    }
}

void udpListener(UdpSocket& udp, std::string id)
{
    char buffer[1024];

    while (running)
    {
        users_mutex.lock();

        for (int i = 0; i < users.size(); i++)
        {
            if (std::chrono::steady_clock::now() - users.at(i).lastSeen > std::chrono::seconds(10))
            {
                users.erase(users.begin() + i);
                i--;
            }
        }

        users_mutex.unlock();

        sockaddr_in sender_info;

        int result = udp.receive(buffer, sizeof(buffer), sender_info);

        if (result == SOCKET_ERROR)
        {
            int error = WSAGetLastError();

            if (error == WSAETIMEDOUT)
            {
                continue;
            }

            printMessage("Ошибка получения сообщения:");
            continue;
        }

        if (result > 0)
        {
            User user;
            std::string signature;
            std::string version;
            std::string type;

            int field = 0;

            for (int i = 0; i < result; i++)
            {
                if (buffer[i] == '|')
                {
                    field++;
                }
                else if (field == 0)
                {
                    signature += buffer[i];
                }
                else if (field == 1)
                {
                    version += buffer[i];
                }
                else if (field == 2)
                {
                    type += buffer[i];
                }
                else if (field == 3)
                {
                    user.id += buffer[i];
                }
                else if (field == 4)
                {
                    user.nickname += buffer[i];
                }
            }
            if (signature != "ITTOP" || version != "1")
            {
                continue;
            }

            if (field != 5 || user.id.empty() || user.nickname.empty())
            {
                continue;
            }

            if (buffer[result - 1] != '|')
            {
                continue;
            }

            if (user.id == id)
            {
                continue;
            }
            if (type == "BYE")
            {
                users_mutex.lock();

                for (int i = 0; i < users.size(); i++)
                {
                    if (users.at(i).id == user.id)
                    {
                        users.erase(users.begin() + i);
                        break;
                    }
                }

                users_mutex.unlock();

                continue;
            }

            if (type != "HELLO")
            {
                continue;
            }

            user.ip = inet_ntoa(sender_info.sin_addr);
            user.lastSeen = std::chrono::steady_clock::now();

            users_mutex.lock();

            bool found = false;

            for (int i = 0; i < users.size(); i++)
            {
                if (users.at(i).id == user.id)
                {
                    found = true;
                    users.at(i).ip = user.ip;
                    users.at(i).nickname = user.nickname;
                    users.at(i).lastSeen = user.lastSeen;
                    break;
                }
            }

            if (found == false)
            {
                users.push_back(user);
            }

            users_mutex.unlock();
        }
    }
}

void broadcastMessage(UdpSocket& udp, std::string id, std::string nickname, std::string type)
{
    sockaddr_in receiver_info;
    SecureZeroMemory(&receiver_info, sizeof(receiver_info));

    receiver_info.sin_family = AF_INET;
    receiver_info.sin_port = htons(49500);
    receiver_info.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    std::string message = "ITTOP|1|" + type + "|" + id + "|" + nickname + "|";
    udp.send(&message[0], receiver_info);
}

void udpBroadcaster(UdpSocket& udp, std::string id, std::string nickname)
{
    while (running)
    {
        broadcastMessage(udp, id, nickname, "HELLO");

        std::this_thread::sleep_for(std::chrono::seconds(3));
    }
}

void showUsers()
{
    std::string message;
    users_mutex.lock();

    if (users.empty())
    {
        message = "Нет пользователей в сети";
    }
    else
    {
        message = "Пользователи в сети:\n";

        for (int i = 0; i < users.size(); i++)
        {
            message += std::to_string(i + 1) + ". ";
            message += "ID: " + users.at(i).id;
            message += "\tНикнейм: " + users.at(i).nickname;
            message += "\tIP: " + users.at(i).ip + "\n";
        }
    }

    users_mutex.unlock();
    printMessage(message);
}
std::string getUserIp(std::string receiver_id)
{
    std::string ip;

    users_mutex.lock();

    for (int i = 0; i < users.size(); i++)
    {
        if (users.at(i).id == receiver_id)
        {
            ip = users.at(i).ip;
            break;
        }
    }

    users_mutex.unlock();

    return ip;
}
void sendPrivateMessage(std::string id, std::string nickname, std::string receiver_id, std::string text)
{
    std::string ip = getUserIp(receiver_id);

    if (ip.empty())
    {
        printMessage("Пользователь не найден");
        return;
    }

    TcpClient client;

    if (!client.create()) return;

    if (!client.connectTo(ip)) return;

    if (!client.sendMessage(id, nickname, text)) return;

    if (client.receiveAck(receiver_id))
    {
        printMessage("Сообщение успешно доставлено");
    }
    else
    {
        printMessage("Подтверждение не получено");
    }
}
int main()
{
    system("chcp 1251");
    Winsock winsock;

    std::cout << "Инициализация сокетов...\t\t";

    if (!winsock.initialize()) return 1;

    std::cout << "Успех\n";
    UdpSocket udp;

    std::cout << "Создание UDP-сокета...\t\t";

    if (!udp.create()) return 0;
    

    std::cout << "Успех\n" << "Привязка UDP-сокета...\t\t";

    if (!udp.bindSocket()) return 0;
    

    std::cout << "Успех\n" << "Настройка широковещания...\t";

    if (!udp.enableBroadcast())return 0;

    std::cout << "Успех\n" << "Настройка тайм-аута...\t\t";

    if (!udp.setTimeout()) return 0;

    std::cout << "Успех\n";
    TcpServer server;

    std::cout << "Создание TCP-сокета...\t\t";

    if (!server.create()) return 0;

    std::cout << "Успех\n" << "Привязка TCP-сокета...\t\t";

    if (!server.bindSocket()) return 0;
    

    std::cout << "Успех\n" << "Запуск TCP-сервера...\t\t";

    if (!server.listenSocket())return 0;
    

    std::cout << "Успех\n";
    std::string id;
    std::string nickname;

    std::cout << "Введите ваш ID: ";
    std::getline(std::cin, id);
    if (id.empty() || id.find('|') < id.size())
    {
        std::cout << "Некорректный ID" << std::endl;
        return 1;
    }
    std::cout << "Введите ваш никнейм: ";
    std::getline(std::cin, nickname);
    if (nickname.empty() || nickname.find('|') < nickname.size())
    {
        std::cout << "Некорректный никнейм" << std::endl;
        return 0;
    }

    std::thread listener(udpListener, std::ref(udp), id);
    std::thread broadcaster(udpBroadcaster, std::ref(udp), id, nickname);
    std::thread tcp_server(tcpListener, std::ref(server), id, nickname);
    std::string command;

    printMessage("Введите команду");

    while (std::getline(std::cin, command) && command != "/exit")
    {
        std::istringstream input(command);
        std::string command_type;
        input >> command_type;
        if (command_type == "/list") showUsers();
        
        else if (command_type == "/msg")
        {
            std::string receiver_id;
            std::string text;

            input >> receiver_id;
            input.ignore();
            std::getline(input, text);
            if (receiver_id.empty() || text.empty())
            {
                printMessage("Ошибка ввода команды");
            }
            else
            {
                sendPrivateMessage(id, nickname, receiver_id, text);
            }
        }
        else
        {
            printMessage("Неизвестная команда");
        }

        printMessage("Введите команду");
    }

    running = false;

    if (!server.wakeUp()) printMessage("Ошибка разблокировки TCP-сервера");
    

    broadcaster.join();

    broadcastMessage(udp, id, nickname, "BYE");

    listener.join();
    tcp_server.join();
    std::cout << "Программа завершила работу\n";
    
}
