#include <iostream>
#include <thread>
#include <string>
#include <cstring>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <chrono>
#include <sstream>

using namespace std;
using namespace std::chrono;

void send_task_to_worker(int port, long long start, long long end, long long &partial_sum) {
    int sock = 0;
    struct sockaddr_in serv_addr;
    char buffer[1024] = {0};

    sock = socket(AF_INET, SOCK_STREAM, 0);
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(port);
    inet_pton(AF_INET, "127.0.0.1", &serv_addr.sin_addr);

    if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        cout << "Connection Failed to Port " << port << endl;
        return;
    }

    // Get current time in milliseconds to send as timestamp
    auto now = duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
    
    // Payload: start end timestamp
    string task = to_string(start) + " " + to_string(end) + " " + to_string(now);
    send(sock, task.c_str(), task.length(), 0);

    read(sock, buffer, 1024);
    
    // Parse the returned metrics from worker
    long long compute_time, latency, energy;
    double cpu_usage;
    stringstream ss(buffer);
    ss >> partial_sum >> compute_time >> latency >> cpu_usage >> energy;

    cout << "[Metrics Port " << port << "] " 
         << "Sum: " << partial_sum 
         << " | Latency: " << latency << "ms"
         << " | Compute: " << compute_time << "ms"
         << " | CPU: " << cpu_usage << "%"
         << " | Energy: " << energy << " uJ" << endl;
    
    close(sock);
}

int main() {
    long long total_sum = 0, p1_sum = 0, p2_sum = 0, p3_sum = 0;

    cout << "--- DISTRIBUTED ENGINE: PHASE 1 PROFILING ---" << endl;
    
    // Start total wall-clock timer
    auto master_start = high_resolution_clock::now();

    thread worker1(send_task_to_worker, 8001, 1, 1000000000, std::ref(p1_sum));
    thread worker2(send_task_to_worker, 8002, 1000000001, 2000000000, std::ref(p2_sum));
    thread worker3(send_task_to_worker, 8003, 2000000001, 3000000000, std::ref(p3_sum));

    worker1.join();
    worker2.join();
    worker3.join();

    // Stop total wall-clock timer
    auto master_end = high_resolution_clock::now();
    long long total_time = duration_cast<milliseconds>(master_end - master_start).count();

    total_sum = p1_sum + p2_sum + p3_sum;

    cout << "-----------------------------------------" << endl;
    cout << "[Master] Aggregated Final Result: " << total_sum << endl;
    cout << "[Master] Total Wall-clock Execution Time: " << total_time << " ms" << endl;
    
    return 0;
}