#include <iostream>
#include <vector>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <chrono>
#include <thread>

using namespace std;
using namespace std::chrono;

const int PORT = 8080;
const int N = 2000;

void send_data(int sock, const void* data, size_t size) {
    size_t total_sent = 0;
    const char* ptr = static_cast<const char*>(data);
    while (total_sent < size) {
        ssize_t sent = send(sock, ptr + total_sent, size - total_sent, 0);
        if (sent <= 0) {
            cerr << "Error sending data" << endl;
            exit(EXIT_FAILURE);
        }
        total_sent += sent;
    }
}

void recv_data(int sock, void* data, size_t size) {
    size_t total_received = 0;
    char* ptr = static_cast<char*>(data);
    while (total_received < size) {
        ssize_t received = recv(sock, ptr + total_received, size - total_received, 0);
        if (received <= 0) {
            cerr << "Error receiving data" << endl;
            exit(EXIT_FAILURE);
        }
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

    cout << "--- GPU DISTRIBUTED MASTER ---" << endl;
    cout << "Matrix Size: " << N << "x" << N << " | Workers: " << num_workers << endl;
    cout << "Allocating memory..." << endl;

    vector<int> A(N * N, 1);
    vector<int> B(N * N, 2);
    vector<long long> C(N * N, 0);

    int server_fd;
    struct sockaddr_in address;
    int opt = 1;

    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
        perror("socket failed");
        exit(EXIT_FAILURE);
    }

    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt, sizeof(opt))) {
        perror("setsockopt");
        exit(EXIT_FAILURE);
    }

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("bind failed");
        exit(EXIT_FAILURE);
    }

    if (listen(server_fd, num_workers) < 0) {
        perror("listen");
        exit(EXIT_FAILURE);
    }

    cout << "Waiting for " << num_workers << " GPU workers to connect..." << endl;
    vector<int> worker_sockets;
    for (int i = 0; i < num_workers; i++) {
        int new_socket;
        int addrlen = sizeof(address);
        if ((new_socket = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen)) < 0) {
            perror("accept");
            exit(EXIT_FAILURE);
        }
        worker_sockets.push_back(new_socket);
        cout << "Worker " << i + 1 << " connected." << endl;
    }

    auto start_time = high_resolution_clock::now();

    cout << "Broadcasting Matrix B and sending row chunks of A..." << endl;
    for (int i = 0; i < num_workers; i++) {
        int start_row = i * rows_per_worker;
        int num_rows = (i == num_workers - 1) ? (N - start_row) : rows_per_worker;

        // Send matrix dimensions
        send_data(worker_sockets[i], &N, sizeof(int));
        send_data(worker_sockets[i], &start_row, sizeof(int));
        send_data(worker_sockets[i], &num_rows, sizeof(int));

        // Send the chunk of Matrix A and FULL Matrix B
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

    auto end_time = high_resolution_clock::now();
    long long total_time = duration_cast<milliseconds>(end_time - start_time).count();

    close(server_fd);

    cout << "-----------------------------------------" << endl;
    cout << "Sample Result [0][0]: " << C[0] << " (Expected: 4000)" << endl;
    cout << "Total Distributed Execution Time: " << total_time << " ms" << endl;
    cout << "-----------------------------------------" << endl;

    return 0;
}