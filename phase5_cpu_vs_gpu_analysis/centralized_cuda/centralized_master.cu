#include <iostream>
#include <chrono>
#include <cuda_runtime.h>
#include <thread>
#include <atomic>
#include <vector>
#include <numeric>
#include <nvml.h> // NVIDIA Sensor Library

using namespace std;
using namespace std::chrono;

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
        this_thread::sleep_for(milliseconds(5)); // 5ms precision
    }
}

// --- The GPU KERNEL ---
__global__ void matrixMul(int *A, int *B, long long *C, int N) {
    int row = blockIdx.y * blockDim.y + threadIdx.y;
    int col = blockIdx.x * blockDim.x + threadIdx.x;

    if (row < N && col < N) {
        long long cell_value = 0;
        for (int k = 0; k < N; k++) {
            cell_value += (long long)A[row * N + k] * B[k * N + col];
        }
        C[row * N + col] = cell_value;
    }
}

int main() {
    int N = 2000;
    size_t bytes_int = N * N * sizeof(int);
    size_t bytes_ll = N * N * sizeof(long long);

    cout << "--- GPU CENTRALIZED EXECUTION (WITH TRUE ENERGY SENSING) ---" << endl;
    cout << "Allocating memory for " << N << "x" << N << " matrix..." << endl;

    int *h_A = new int[N * N];
    int *h_B = new int[N * N];
    long long *h_C = new long long[N * N];

    for (int i = 0; i < N * N; i++) {
        h_A[i] = 1;
        h_B[i] = 2;
    }

    int *d_A, *d_B;
    long long *d_C;
    cudaMalloc(&d_A, bytes_int);
    cudaMalloc(&d_B, bytes_int);
    cudaMalloc(&d_C, bytes_ll);

    // --- INITIALIZE NVML ---
    bool nvml_ready = false;
    nvmlDevice_t device;
    if (nvmlInit() == NVML_SUCCESS && nvmlDeviceGetHandleByIndex(0, &device) == NVML_SUCCESS) {
        nvml_ready = true;
        cout << "[System] NVML Hardware Sensor Initialized." << endl;
    } else {
        cout << "[Warning] NVML failed." << endl;
    }

    // --- START TIMERS AND MONITOR ---
    auto compute_start = steady_clock::now();
    thread power_thread;

    if (nvml_ready) {
        is_computing = true;
        power_thread = thread(monitor_power, device, compute_start);
    }

    // --- DATA TRANSFER AND COMPUTE ---
    cudaMemcpy(d_A, h_A, bytes_int, cudaMemcpyHostToDevice);
    cudaMemcpy(d_B, h_B, bytes_int, cudaMemcpyHostToDevice);

    dim3 threadsPerBlock(16, 16);
    dim3 blocksPerGrid((N + threadsPerBlock.x - 1) / threadsPerBlock.x, 
                       (N + threadsPerBlock.y - 1) / threadsPerBlock.y);

    matrixMul<<<blocksPerGrid, threadsPerBlock>>>(d_A, d_B, d_C, N);
    cudaDeviceSynchronize();

    cudaMemcpy(h_C, d_C, bytes_ll, cudaMemcpyDeviceToHost);

    // --- STOP TIMERS AND MONITOR ---
    if (nvml_ready) {
        is_computing = false;
        if (power_thread.joinable()) power_thread.join();
        nvmlShutdown();
    }
    auto compute_end = steady_clock::now();

    // --- ENERGY INTEGRATION MATH ---
    long long compute_time_ms = duration_cast<milliseconds>(compute_end - compute_start).count();
    double total_duration_sec = duration<double>(compute_end - compute_start).count();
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

    // --- FINAL REPORT ---
    cout << "-----------------------------------------" << endl;
    cout << "[GPU] Sample Result Cell [0][0]: " << h_C[0] << " (Expected: 4000)" << endl;
    cout << "[GPU] Total Time (Transfer + Compute): " << compute_time_ms << " ms" << endl;
    
    if (nvml_ready) {
        cout << "--- GPU ENERGY REPORT ---" << endl;
        cout << "Samples Collected (Trapezoidal Rule): " << power_log.size() << endl;
        cout << "Average True GPU Power: " << average_power << " Watts" << endl;
        cout << "Total Energy Consumed: " << total_energy_joules << " Joules" << endl;
    }
    cout << "-----------------------------------------" << endl;

    cudaFree(d_A); cudaFree(d_B); cudaFree(d_C);
    delete[] h_A; delete[] h_B; delete[] h_C;

    return 0;
}