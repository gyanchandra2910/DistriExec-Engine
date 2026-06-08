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

// --- PHASE 1 METRIC SENSORS ---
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
    listen(server_fd, 20); // Listen queue increased for scale
    
    cout << "[Worker] Ready for O(N^3) Matrix Tasks..." << endl;

    while (true) {
        new_socket = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen);
        memset(buffer, 0, sizeof(buffer));
        read(new_socket, buffer, 1024);
        
        // 1. LATENCY METRIC
        auto receive_time = duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
        int N, start_row, end_row;
        long long master_timestamp;
        sscanf(buffer, "%d %d %d %lld", &N, &start_row, &end_row, &master_timestamp);
        long long latency = receive_time - master_timestamp;

        // 2. METRICS PRE-COMPUTE
        long long idle1 = 0, idle2 = 0;
        long long total1 = getCPUStats(idle1);
        long long energy1 = getEnergy();
        
        auto compute_start = high_resolution_clock::now();

        // 3. THE HEAVY TASK: O(N^3) Matrix Multiplication (Chunked)
        // Dynamically allocating large vectors in RAM
        vector<vector<int>> A(N, vector<int>(N, 1)); // Matrix A filled with 1s
        vector<vector<int>> B(N, vector<int>(N, 2)); // Matrix B filled with 2s
        long long chunk_sum = 0;

        for (int i = start_row; i <= end_row; i++) {
            for (int j = 0; j < N; j++) {
                int cell_value = 0;
                for (int k = 0; k < N; k++) {
                    cell_value += A[i][k] * B[k][j]; // The O(N^3) core
                }
                chunk_sum += cell_value;
            }
        }

        // 4. METRICS POST-COMPUTE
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

        // 5. SEND EVERYTHING BACK
        string result = to_string(chunk_sum) + " " + to_string(compute_time) + " " + 
                        to_string(latency) + " " + to_string(cpu_usage) + " " + 
                        to_string(energy_used_uj);

        send(new_socket, result.c_str(), result.length(), 0);
        close(new_socket);
    }
    return 0;
}