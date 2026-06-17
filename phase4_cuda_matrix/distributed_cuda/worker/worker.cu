#include <iostream>
#include <vector>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <cstring>
#include <cuda_runtime.h>
#include <netdb.h> // The Magic library for Docker DNS

using namespace std;

const int PORT = 8080;

// --- GPU KERNEL ---
__global__ void matrixMulChunk(int *A_chunk, int *B, long long *C_chunk, int num_rows, int N) {
    int row = blockIdx.y * blockDim.y + threadIdx.y;
    int col = blockIdx.x * blockDim.x + threadIdx.x;

    if (row < num_rows && col < N) {
        long long cell_value = 0;
        for (int k = 0; k < N; k++) {
            cell_value += (long long)A_chunk[row * N + k] * B[k * N + col];
        }
        C_chunk[row * N + col] = cell_value;
    }
}

// Socket helpers
void send_data(int sock, const void* data, size_t size) {
    size_t total_sent = 0;
    const char* ptr = static_cast<const char*>(data);
    while (total_sent < size) {
        ssize_t sent = send(sock, ptr + total_sent, size - total_sent, 0);
        if (sent <= 0) { cerr << "Error sending data" << endl; exit(1); }
        total_sent += sent;
    }
}

void recv_data(int sock, void* data, size_t size) {
    size_t total_received = 0;
    char* ptr = static_cast<char*>(data);
    while (total_received < size) {
        ssize_t received = recv(sock, ptr + total_received, size - total_received, 0);
        if (received <= 0) { cerr << "Error receiving data" << endl; exit(1); }
        total_received += received;
    }
}

int main() {
    int sock = 0;
    struct sockaddr_in serv_addr;

    cout << "[Worker] Booting up and looking for Master..." << endl;

    // The Fix: Correctly resolving the hostname "master" inside Docker
    struct hostent *host = gethostbyname("master");
    if (host == NULL) {
        cout << "[Worker] Master not found in DNS yet, retrying..." << endl;
        return -1; 
    }

    while (true) {
        if ((sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
            cout << "Socket creation error" << endl;
            return -1;
        }
        
        memset(&serv_addr, 0, sizeof(serv_addr));
        serv_addr.sin_family = AF_INET;
        serv_addr.sin_port = htons(PORT);
        bcopy((char *)host->h_addr, (char *)&serv_addr.sin_addr.s_addr, host->h_length);

        if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) >= 0) {
            break; // Connected!
        }
        close(sock);
        sleep(1); 
    }

    cout << "[Worker] Connected! Waiting for data chunks..." << endl;

    int N, start_row, num_rows;
    recv_data(sock, &N, sizeof(int));
    recv_data(sock, &start_row, sizeof(int));
    recv_data(sock, &num_rows, sizeof(int));

    cout << "[Worker] Received task: " << num_rows << " rows of " << N << "x" << N << " matrix." << endl;

    vector<int> h_A_chunk(num_rows * N);
    vector<int> h_B(N * N);
    vector<long long> h_C_chunk(num_rows * N);

    recv_data(sock, h_A_chunk.data(), num_rows * N * sizeof(int));
    recv_data(sock, h_B.data(), N * N * sizeof(int));

    cout << "[Worker] Data received. Firing up the GPU..." << endl;

    int *d_A_chunk, *d_B;
    long long *d_C_chunk;
    cudaMalloc(&d_A_chunk, num_rows * N * sizeof(int));
    cudaMalloc(&d_B, N * N * sizeof(int));
    cudaMalloc(&d_C_chunk, num_rows * N * sizeof(long long));

    cudaMemcpy(d_A_chunk, h_A_chunk.data(), num_rows * N * sizeof(int), cudaMemcpyHostToDevice);
    cudaMemcpy(d_B, h_B.data(), N * N * sizeof(int), cudaMemcpyHostToDevice);

    dim3 threadsPerBlock(16, 16);
    dim3 blocksPerGrid((N + threadsPerBlock.x - 1) / threadsPerBlock.x, 
                       (num_rows + threadsPerBlock.y - 1) / threadsPerBlock.y);

    matrixMulChunk<<<blocksPerGrid, threadsPerBlock>>>(d_A_chunk, d_B, d_C_chunk, num_rows, N);
    cudaDeviceSynchronize();

    cudaMemcpy(h_C_chunk.data(), d_C_chunk, num_rows * N * sizeof(long long), cudaMemcpyDeviceToHost);

    cudaFree(d_A_chunk); cudaFree(d_B); cudaFree(d_C_chunk);

    cout << "[Worker] GPU Math complete. Sending results back to Master..." << endl;
    send_data(sock, h_C_chunk.data(), num_rows * N * sizeof(long long));

    close(sock);
    return 0;
}