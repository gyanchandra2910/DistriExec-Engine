#include <iostream>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <chrono>
#include <fstream>
#include <vector>

using namespace std;
using namespace std::chrono;

// --- SENSORS ---
long long getCPUStats(long long &idleTime) {
    ifstream file("/proc/stat");
    string cpu;
    long long user, nice, system, idle, iowait, irq, softirq, steal;
    if (file >> cpu >> user >> nice >> system >> idle >> iowait >> irq >> softirq >> steal) {
        idleTime = idle + iowait;
        return user + nice + system + idle + iowait + irq + softirq + steal;
    }
    return 0;
}

long long getEnergy() {
    ifstream file("/sys/class/powercap/intel-rapl/intel-rapl:0/energy_uj");
    long long energy = 0;
    if (file.is_open()) file >> energy;
    return energy;
}

int main() {
    int server_fd, new_socket;
    struct sockaddr_in address;
    int opt = 1, addrlen = sizeof(address);
    char buffer[1024] = {0};

    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt, sizeof(opt));

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(8080);
    bind(server_fd, (struct sockaddr *)&address, sizeof(address));
    listen(server_fd, 50); // Increased queue size to handle up to 40 connections
    
    cout << "[Worker] Ready for tasks..." << endl;

    while (true) {
        new_socket = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen);
        memset(buffer, 0, sizeof(buffer));
        read(new_socket, buffer, 1024);
        
        auto receive_time = duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
        int N, start_row, end_row;
        long long master_timestamp;
        sscanf(buffer, "%d %d %d %lld", &N, &start_row, &end_row, &master_timestamp);
        long long latency = receive_time - master_timestamp;

        long long idle1 = 0, idle2 = 0;
        long long total1 = getCPUStats(idle1);
        long long energy1 = getEnergy();
        
        auto compute_start = high_resolution_clock::now();

        vector<vector<int>> A(N, vector<int>(N, 1));
        vector<vector<int>> B(N, vector<int>(N, 2));
        long long chunk_sum = 0;

        for (int i = start_row; i <= end_row; i++) {
            for (int j = 0; j < N; j++) {
                int cell_value = 0;
                for (int k = 0; k < N; k++) {
                    cell_value += A[i][k] * B[k][j];
                }
                chunk_sum += cell_value;
            }
        }

        auto compute_end = high_resolution_clock::now();
        long long total2 = getCPUStats(idle2);
        long long energy2 = getEnergy();

        long long compute_time = duration_cast<milliseconds>(compute_end - compute_start).count();
        long long energy_used_uj = energy2 - energy1; 
        
        double cpu_usage = 0.0;
        if (total2 > total1) {
            long long total_diff = total2 - total1;
            long long idle_diff = idle2 - idle1;
            cpu_usage = ((double)(total_diff - idle_diff) / total_diff) * 100.0;
        }

        string result = to_string(chunk_sum) + " " + to_string(compute_time) + " " + 
                        to_string(latency) + " " + to_string(cpu_usage) + " " + 
                        to_string(energy_used_uj);

        send(new_socket, result.c_str(), result.length(), 0);
        close(new_socket);
    }
    return 0;
}