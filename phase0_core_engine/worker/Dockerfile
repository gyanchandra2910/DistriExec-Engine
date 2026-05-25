# Base C++ image use kar rahe hain
FROM gcc:latest

# Working directory set kar
WORKDIR /app

# Worker code ko container mein copy kar
COPY worker.cpp .

# Code compile kar
RUN g++ -o worker worker.cpp

# Port open kar
EXPOSE 8080

# Run command
CMD ["./worker"]