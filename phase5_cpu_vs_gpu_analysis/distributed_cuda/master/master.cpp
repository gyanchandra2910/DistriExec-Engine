#include <iostream>
#include <vector>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <chrono>
#include <thread>
#include <atomic>
#include <numeric>
#include <nvml.h> // NVIDIA Management Library

using namespace std;
using namespace std::chrono;

const int PORT = 8080;
const int N = 2000;

// --- ENERGY MONITORING DATA STRUCTURES ---
struct PowerSample {
    double timestamp_sec;
    float power_watts;
};

atomic<bool> is_computing(false);
vector<PowerSample> power_log;

// --- BACKGROUND HARDWARE MONITOR THREAD ---
void monitor_power(nvmlDevice_t device, steady_clock::time_point start_wall_time) {
    while (is_computing) {
        unsigned int power_mw = 0;
        if (nvmlDeviceGetPowerUsage(device, &power_mw) == NVML_SUCCESS) {
            auto current_time = steady_clock::now();
            double elapsed_sec = duration<double>(current_time - start_wall_time).count();
            power_log.push_back({elapsed_sec, power_mw / 1000.0f});
        }
        this_thread::sleep_for(milliseconds(5)); // High-resolution sampling
    }
}

// --- NETWORK HELPERS ---
void send_data(int sock, const void* data, size_t size) {
    size_t total_sent = 0;
    const char* ptr = static_cast<const char*>(data);
    while (total_sent < size) {
        ssize_t sent = send(sock, ptr + total_sent, size - total_sent, 0);
        if (sent <= 0) { cerr << "Error sending data" << endl; exit(EXIT_FAILURE); }
        total_sent += sent;
    }
}

void recv_data(int sock, void* data, size_t size) {
    size_t total_received = 0;
    char* ptr = static_cast<char*>(data);
    while (total_received < size) {
        ssize_t received = recv(sock, ptr + total_received, size - total_received, 0);
        if (received <= 0) { cerr << "Error receiving data" << endl; exit(EXIT_FAILURE); }
        total_received += received;
    }
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        cerr << "Usage: ./master <num_workers>" << endl;
        return 1;
    }

    int num_workers = stoi(argv[1]);
    int rows_per_worker = N / num_workers;

    cout << "--- GPU DISTRIBUTED MASTER (WITH TRUE ENERGY SENSING) ---" << endl;
    cout << "Matrix Size: " << N << "x" << N << " | Workers: " << num_workers << endl;
    cout << "Allocating memory..." << endl;

    vector<int> A(N * N, 1);
    vector<int> B(N * N, 2);
    vector<long long> C(N * N, 0);

    // --- SETUP TCP SERVER ---
    int server_fd;
    struct sockaddr_in address;
    int opt = 1;

    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) { perror("socket failed"); exit(EXIT_FAILURE); }
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt, sizeof(opt))) { perror("setsockopt"); exit(EXIT_FAILURE); }

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) { perror("bind failed"); exit(EXIT_FAILURE); }
    if (listen(server_fd, num_workers) < 0) { perror("listen"); exit(EXIT_FAILURE); }

    cout << "Waiting for " << num_workers << " GPU workers to connect..." << endl;
    vector<int> worker_sockets;
    for (int i = 0; i < num_workers; i++) {
        int new_socket;
        int addrlen = sizeof(address);
        if ((new_socket = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen)) < 0) {
            perror("accept"); exit(EXIT_FAILURE);
        }
        worker_sockets.push_back(new_socket);
        cout << "Worker " << i + 1 << " connected." << endl;
    }

    // --- INITIALIZE NVML (NVIDIA GPU SENSOR) ---
    bool nvml_ready = false;
    nvmlDevice_t device;
    if (nvmlInit() == NVML_SUCCESS && nvmlDeviceGetHandleByIndex(0, &device) == NVML_SUCCESS) {
        nvml_ready = true;
        cout << "[System] NVML Hardware Sensor Initialized." << endl;
    } else {
        cout << "[Warning] NVML failed. Master container might not have GPU access." << endl;
    }

    // --- START TIMERS AND POWER MONITOR ---
    cout << "Broadcasting Matrix B and sending row chunks of A..." << endl;
    auto start_time = steady_clock::now();
    thread power_thread;

    if (nvml_ready) {
        is_computing = true;
        power_thread = thread(monitor_power, device, start_time);
    }

    // --- DISTRIBUTED COMPUTE LOGIC ---
    for (int i = 0; i < num_workers; i++) {
        int start_row = i * rows_per_worker;
        int num_rows = (i == num_workers - 1) ? (N - start_row) : rows_per_worker;

        send_data(worker_sockets[i], &N, sizeof(int));
        send_data(worker_sockets[i], &start_row, sizeof(int));
        send_data(worker_sockets[i], &num_rows, sizeof(int));

        send_data(worker_sockets[i], A.data() + (start_row * N), num_rows * N * sizeof(int));
        send_data(worker_sockets[i], B.data(), N * N * sizeof(int));
    }

    cout << "Waiting for GPU computed results..." << endl;
    for (int i = 0; i < num_workers; i++) {
        int start_row = i * rows_per_worker;
        int num_rows = (i == num_workers - 1) ? (N - start_row) : rows_per_worker;
        
        recv_data(worker_sockets[i], C.data() + (start_row * N), num_rows * N * sizeof(long long));
        close(worker_sockets[i]);
    }

    // --- STOP TIMERS AND POWER MONITOR ---
    if (nvml_ready) {
        is_computing = false;
        if (power_thread.joinable()) power_thread.join();
        nvmlShutdown();
    }
    auto end_time = steady_clock::now();
    close(server_fd);

    // --- MATHEMATICAL INTEGRATION FOR ENERGY ---
    double total_duration_sec = duration<double>(end_time - start_time).count();
    long long total_time_ms = duration_cast<milliseconds>(end_time - start_time).count();
    double total_energy_joules = 0.0;

    if (power_log.size() > 1) {
        for (size_t i = 0; i < power_log.size() - 1; ++i) {
            double dt = power_log[i+1].timestamp_sec - power_log[i].timestamp_sec;
            float avg_p_interval = (power_log[i].power_watts + power_log[i+1].power_watts) / 2.0f;
            total_energy_joules += (avg_p_interval * dt);
        }
    } else if (power_log.size() == 1) {
        total_energy_joules = power_log[0].power_watts * total_duration_sec;
    }
    
    double average_power = (total_duration_sec > 0) ? (total_energy_joules / total_duration_sec) : 0.0;

    // --- FINAL REPORT PRINTING ---
    cout << "-----------------------------------------" << endl;
    cout << "Sample Result [0][0]: " << C[0] << " (Expected: 4000)" << endl;
    cout << "Total Distributed Execution Time: " << total_time_ms << " ms" << endl;
    
    if (nvml_ready) {
        cout << "--- GPU ENERGY REPORT ---" << endl;
        cout << "Samples Collected (Trapezoidal Rule): " << power_log.size() << endl;
        cout << "Average True GPU Power: " << average_power << " Watts" << endl;
        cout << "Total Energy Consumed: " << total_energy_joules << " Joules" << endl;
    }
    cout << "-----------------------------------------" << endl;

    return 0;
}