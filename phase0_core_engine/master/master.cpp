#include <iostream>
#include <thread>
#include <vector>
#include <string>
#include <cstring>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>

using namespace std;

// Worker se baat karne ka function
void send_task_to_worker(int port, long long start, long long end, long long &partial_sum) {
    int sock = 0;
    struct sockaddr_in serv_addr;
    char buffer[1024] = {0};

    sock = socket(AF_INET, SOCK_STREAM, 0);
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(port);
    inet_pton(AF_INET, "127.0.0.1", &serv_addr.sin_addr); // Connecting to localhost mapped ports

    // Connect to Docker Worker
    if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        cout << "Connection Failed to Port " << port << endl;
        return;
    }

    // Task Bhej
    string task = to_string(start) + " " + to_string(end);
    send(sock, task.c_str(), task.length(), 0);
    cout << "[Master] Sent " << task << " to Worker on Port " << port << endl;

    // Result Receive kar
    read(sock, buffer, 1024);
    partial_sum = stoll(buffer);
    
    close(sock);
}

int main() {
    long long total_sum = 0;
    long long p1_sum = 0, p2_sum = 0, p3_sum = 0;

    cout << "--- DISTRIBUTED TASK EXECUTION ENGINE ---" << endl;
    cout << "Dividing job of 3 Billion iterations into 3 Docker Containers..." << endl;

    // 3 Threads create kar rahe hain (Parallel Execution)
    thread worker1(send_task_to_worker, 8001, 1, 1000000000, std::ref(p1_sum));
    thread worker2(send_task_to_worker, 8002, 1000000001, 2000000000, std::ref(p2_sum));
    thread worker3(send_task_to_worker, 8003, 2000000001, 3000000000, std::ref(p3_sum));

    // Wait for all workers to finish
    worker1.join();
    worker2.join();
    worker3.join();

    // Aggregation
    total_sum = p1_sum + p2_sum + p3_sum;

    cout << "-----------------------------------------" << endl;
    cout << "[Master] Aggregated Final Result: " << total_sum << endl;
    
    return 0;
}