# Official NVIDIA CUDA Toolkit image
FROM nvidia/cuda:12.2.0-devel-ubuntu22.04

# Install basic networking tools if needed
RUN apt-get update && apt-get install -y net-tools iputils-ping && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY worker.cu .

# Compile using nvcc instead of g++
RUN nvcc -o worker worker.cu -O3

ENTRYPOINT ["./worker"]