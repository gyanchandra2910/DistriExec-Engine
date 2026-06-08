FROM gcc:latest
WORKDIR /app
COPY worker.cpp .
RUN g++ -o worker worker.cpp
EXPOSE 8080
CMD ["./worker"]