FROM nvidia/cuda:11.8.0-devel-ubuntu22.04

WORKDIR /app

RUN apt-get update && apt-get install -y g++

COPY master.cpp .

# FIXED: Added Include (-I) and Library (-L) paths so g++ can find NVML
RUN g++ -o master master.cpp -O3 -I/usr/local/cuda/include -L/usr/local/cuda/lib64/stubs -L/usr/local/cuda/lib64 -lnvidia-ml

ENTRYPOINT ["./master"]