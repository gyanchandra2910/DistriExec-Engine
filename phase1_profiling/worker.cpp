#include <iostream>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <chrono>
#include <fstream>
#include <sstream>

using namespace std;
using namespace std::chrono;

// Function to read total CPU time and Idle time from /proc/stat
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

// Function to read Energy consumed in microjoules
long long getEnergy() {
    // Note: This path works on modern Linux kernels for both Intel and AMD Ryzen
    ifstream file("/sys/class/powercap/intel-rapl/intel-rapl:0/energy_uj");
    long long energy = 0;
    if (file.is_open()) {
        file >> energy;
    }
    return energy;
}

int main() {
    int server_fd, new_socket;
    struct sockaddr_in address;
    int opt = 1;
    int addrlen = sizeof(address);
    char buffer[1024] = {0};

    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt, sizeof(opt));

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(8080);

    bind(server_fd, (struct sockaddr *)&address, sizeof(address));
    listen(server_fd, 3);
    
    cout << "[Worker] Ready and listening for Master's orders..." << endl;

    while (true) {
        new_socket = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen);
        memset(buffer, 0, sizeof(buffer));
        read(new_socket, buffer, 1024);
        
        // 1. LATENCY CALCULATION
        auto receive_time = duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
        long long start, end, master_timestamp;
        sscanf(buffer, "%lld %lld %lld", &start, &end, &master_timestamp);
        
        long long latency = receive_time - master_timestamp;

        // 2. PRE-COMPUTE STATS (CPU & Energy)
        long long idle1 = 0, idle2 = 0;
        long long total1 = getCPUStats(idle1);
        long long energy1 = getEnergy();
        
        auto compute_start = high_resolution_clock::now();

        // 3. COMPUTATION (The Job)
        long long sum = 0;
        for (long long i = start; i <= end; i++) {
            sum += i;
        }

        // 4. POST-COMPUTE STATS
        auto compute_end = high_resolution_clock::now();
        long long total2 = getCPUStats(idle2);
        long long energy2 = getEnergy();

        // Calculate final metrics
        long long compute_time = duration_cast<milliseconds>(compute_end - compute_start).count();
        long long energy_used_uj = energy2 - energy1; // in micro-joules
        
        double cpu_usage = 0.0;
        if (total2 > total1) {
            long long total_diff = total2 - total1;
            long long idle_diff = idle2 - idle1;
            cpu_usage = ((double)(total_diff - idle_diff) / total_diff) * 100.0;
        }

        // 5. SEND ALL DATA BACK
        // Format: sum compute_time latency cpu_usage energy
        string result = to_string(sum) + " " + 
                        to_string(compute_time) + " " + 
                        to_string(latency) + " " + 
                        to_string(cpu_usage) + " " + 
                        to_string(energy_used_uj);

        send(new_socket, result.c_str(), result.length(), 0);
        close(new_socket);
    }
    return 0;
}
