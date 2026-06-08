#include <iostream>
#include <thread>
#include <vector>
#include <string>
#include <cstring>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <chrono>
#include <sstream>

using namespace std;
using namespace std::chrono;

// Thread function: Sends chunk data to a specific worker port
void send_task_to_worker(int port, int N, int start_row, int end_row, long long &partial_sum) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in serv_addr;
    char buffer[1024] = {0};

    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(port);
    inet_pton(AF_INET, "127.0.0.1", &serv_addr.sin_addr);

    // Try to connect to the Docker worker
    if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        cout << "[ERROR] Worker on port " << port << " not ready!" << endl;
        return;
    }

    // Embed current timestamp for latency calculation
    auto now = duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
    string task = to_string(N) + " " + to_string(start_row) + " " + to_string(end_row) + " " + to_string(now);
    send(sock, task.c_str(), task.length(), 0);

    // Block and wait for the worker to finish O(N^3) math and return metrics
    // WARNING: This will block for minutes during the N=5000 stress test
    read(sock, buffer, 1024);
    
    long long compute_time, latency, energy;
    double cpu_usage;
    stringstream ss(buffer);
    ss >> partial_sum >> compute_time >> latency >> cpu_usage >> energy;

    // Print the received metrics for this specific worker
    cout << "[Port " << port << "] "
         << "Lat: " << latency << "ms | "
         << "Comp: " << compute_time << "ms | "
         << "CPU: " << cpu_usage << "% | "
         << "Energy: " << energy << " uJ" << endl;
    
    close(sock);
}

int main() {
    int N = 5000; // STRESS TEST: 5000x5000 Matrix
    int num_workers = 20;
    int rows_per_worker = N / num_workers; // 5000/20 = 250 rows per worker
    
    long long total_matrix_sum = 0;
    vector<long long> partial_sums(num_workers, 0);
    vector<thread> workers;

    cout << "--- PHASE 2: O(N^3) DISTRIBUTED MATRIX COMPUTATION ---" << endl;
    cout << "Dispatching a " << N << "x" << N << " Matrix across " << num_workers << " nodes..." << endl;
    cout << "[WARNING] Initiating Extreme Hardware Stress Test..." << endl;
    
    auto master_start = high_resolution_clock::now();

    // Dynamically spawn 20 threads for ports 8001 to 8020
    for (int i = 0; i < num_workers; i++) {
        int port = 8001 + i;
        int start_row = i * rows_per_worker;
        int end_row = (i == num_workers - 1) ? (N - 1) : (start_row + rows_per_worker - 1);
        
        workers.push_back(thread(send_task_to_worker, port, N, start_row, end_row, std::ref(partial_sums[i])));
    }

    // Wait for all 20 threads to complete their execution
    for (auto &th : workers) {
        if (th.joinable()) th.join();
    }

    auto master_end = high_resolution_clock::now();
    long long total_time = duration_cast<milliseconds>(master_end - master_start).count();

    // Aggregate all partial matrix sums
    for (int i = 0; i < num_workers; i++) {
        total_matrix_sum += partial_sums[i];
    }

    cout << "-----------------------------------------" << endl;
    cout << "[Master] Matrix Chunking & Assembly Complete!" << endl;
    cout << "[Master] Final Matrix Total Sum: " << total_matrix_sum << endl;
    cout << "[Master] Total Wall-clock Time: " << total_time << " ms" << endl;
    
    return 0;
}