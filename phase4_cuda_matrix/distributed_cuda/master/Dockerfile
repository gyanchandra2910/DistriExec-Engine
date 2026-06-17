FROM gcc:latest
WORKDIR /app
COPY master.cpp .
RUN g++ -o master master.cpp -O3
ENTRYPOINT ["./master"]