#include <iostream>
#include <chrono>
#include <cuda_runtime.h>

using namespace std;
using namespace std::chrono;

// --- The GPU KERNEL (Ye 2048 GPU cores par ek saath chalega) ---
__global__ void matrixMul(int *A, int *B, long long *C, int N) {
    int row = blockIdx.y * blockDim.y + threadIdx.y;
    int col = blockIdx.x * blockDim.x + threadIdx.x;

    if (row < N && col < N) {
        long long cell_value = 0;
        for (int k = 0; k < N; k++) {
            // Formula for Matrix Multiplication
            cell_value += (long long)A[row * N + k] * B[k * N + col];
        }
        C[row * N + col] = cell_value;
    }
}

int main() {
    int N = 2000;
    size_t bytes_int = N * N * sizeof(int);
    size_t bytes_ll = N * N * sizeof(long long);

    cout << "--- GPU CENTRALIZED EXECUTION BASELINE ---" << endl;
    cout << "Allocating memory for " << N << "x" << N << " matrix..." << endl;

    // 1. Allocate Host (CPU) Memory
    int *h_A = new int[N * N];
    int *h_B = new int[N * N];
    long long *h_C = new long long[N * N];

    // Initialize matrices
    for (int i = 0; i < N * N; i++) {
        h_A[i] = 1;
        h_B[i] = 2;
    }

    // 2. Allocate Device (GPU) Memory
    int *d_A, *d_B;
    long long *d_C;
    cudaMalloc(&d_A, bytes_int);
    cudaMalloc(&d_B, bytes_int);
    cudaMalloc(&d_C, bytes_ll);

    auto compute_start = high_resolution_clock::now();

    // 3. Copy data from CPU to GPU
    cudaMemcpy(d_A, h_A, bytes_int, cudaMemcpyHostToDevice);
    cudaMemcpy(d_B, h_B, bytes_int, cudaMemcpyHostToDevice);

    // 4. Set up GPU Grid Execution
    dim3 threadsPerBlock(16, 16);
    dim3 blocksPerGrid((N + threadsPerBlock.x - 1) / threadsPerBlock.x, 
                       (N + threadsPerBlock.y - 1) / threadsPerBlock.y);

    // 5. Fire the GPU!
    matrixMul<<<blocksPerGrid, threadsPerBlock>>>(d_A, d_B, d_C, N);
    
    // Wait for all GPU threads to finish
    cudaDeviceSynchronize();

    // 6. Copy result back from GPU to CPU
    cudaMemcpy(h_C, d_C, bytes_ll, cudaMemcpyDeviceToHost);

    auto compute_end = high_resolution_clock::now();
    long long compute_time = duration_cast<milliseconds>(compute_end - compute_start).count();

    cout << "-----------------------------------------" << endl;
    cout << "[GPU] Sample Result Cell [0][0]: " << h_C[0] << " (Expected: 4000)" << endl;
    cout << "[GPU] Total Time (Transfer + Compute): " << compute_time << " ms" << endl;

    // 7. Clean up memory
    cudaFree(d_A); cudaFree(d_B); cudaFree(d_C);
    delete[] h_A; delete[] h_B; delete[] h_C;

    return 0;
}