#include <iostream>
#include <vector>
#include <chrono>
#include <fstream>
#include <string>

using namespace std;
using namespace std::chrono;

// --- HARDWARE SENSORS ---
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
    int N = 2000;
    cout << "--- CENTRALIZED EXECUTION BASELINE ---" << endl;
    cout << "Starting O(N^3) Matrix Multiplication for " << N << "x" << N << "..." << endl;
    cout << "[WARNING] This will run on a single CPU process and may take a LONG time." << endl;

    // 1. Take Pre-Compute Hardware Snapshot
    long long idle1 = 0, idle2 = 0;
    long long total1 = getCPUStats(idle1);
    long long energy1 = getEnergy();
    
    auto compute_start = high_resolution_clock::now();

    // 2. Allocate Massive Memory
    vector<vector<int>> A(N, vector<int>(N, 1));
    vector<vector<int>> B(N, vector<int>(N, 2));
    long long total_sum = 0;

    // 3. The Sequential O(N^3) Core (No Threads, No Sockets)
    for (int i = 0; i < N; i++) {
        for (int j = 0; j < N; j++) {
            int cell_value = 0;
            for (int k = 0; k < N; k++) {
                cell_value += A[i][k] * B[k][j];
            }
            total_sum += cell_value;
        }
        // Optional progress tracker so you know it's not dead
        if (i % 500 == 0) cout << "Processed " << i << " rows..." << endl;
    }

    // 4. Take Post-Compute Hardware Snapshot
    auto compute_end = high_resolution_clock::now();
    long long total2 = getCPUStats(idle2);
    long long energy2 = getEnergy();

    // 5. Calculate Metrics
    long long compute_time = duration_cast<milliseconds>(compute_end - compute_start).count();
    long long energy_used_uj = energy2 - energy1; 
    
    double cpu_usage = 0.0;
    if (total2 > total1) {
        long long total_diff = total2 - total1;
        long long idle_diff = idle2 - idle1;
        cpu_usage = ((double)(total_diff - idle_diff) / total_diff) * 100.0;
    }

    cout << "-----------------------------------------" << endl;
    cout << "[Centralized] Final Matrix Sum: " << total_sum << endl;
    cout << "[Centralized] Total Execution Time: " << compute_time << " ms" << endl;
    cout << "[Centralized] Average CPU Usage: " << cpu_usage << " %" << endl;
    cout << "[Centralized] Total Energy Consumed: " << energy_used_uj << " uJ" << endl;

    return 0;
}