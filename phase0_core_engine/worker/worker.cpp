#include <iostream>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>

using namespace std;

int main() {
    int server_fd, new_socket;
    struct sockaddr_in address;
    int opt = 1;
    int addrlen = sizeof(address);
    char buffer[1024] = {0};

    // Socket create kar rahe hain
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt, sizeof(opt));

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(8080); // Har container apne andar 8080 pe sunega

    bind(server_fd, (struct sockaddr *)&address, sizeof(address));
    listen(server_fd, 3);
    
    cout << "[Worker] Ready and listening for Master's orders..." << endl;

    // Hamesha on rahega
    while (true) {
        new_socket = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen);
        
        memset(buffer, 0, sizeof(buffer));
        read(new_socket, buffer, 1024);
        
        // Master se data aayega format mein: "start end"
        long long start, end;
        sscanf(buffer, "%lld %lld", &start, &end);
        cout << "[Worker] Received chunk: " << start << " to " << end << ". Calculating..." << endl;

        // Computation (The Job)
        long long sum = 0;
        for (long long i = start; i <= end; i++) {
            sum += i;
        }

        // Result wapas bhej
        string result = to_string(sum);
        send(new_socket, result.c_str(), result.length(), 0);
        cout << "[Worker] Sent result: " << result << endl;
        
        close(new_socket);
    }
    return 0;
}