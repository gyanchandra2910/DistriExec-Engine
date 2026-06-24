import sys

def generate_compose(num_workers):
    content = "version: '3.8'\n\nservices:\n"
    
    # Master service (UPDATE: Added GPU deploy block for NVML Energy Sensor)
    content += f"""  master:
    build:
      context: ../master
    command: ["{num_workers}"]
    ports:
      - "8080:8080"
    networks:
      - cuda_net
    deploy:
      resources:
        reservations:
          devices:
            - driver: nvidia
              count: 1
              capabilities: [gpu]\n\n"""

    # Worker services (Ye pehle jaisa hi hai)
    for i in range(1, num_workers + 1):
        content += f"""  worker{i}:
    build:
      context: ../worker
    depends_on:
      - master
    networks:
      - cuda_net
    deploy:
      resources:
        reservations:
          devices:
            - driver: nvidia
              count: 1
              capabilities: [gpu]\n\n"""

    content += "networks:\n  cuda_net:\n    driver: bridge\n"

    # Save exactly in the compose_files directory
    filename = f"compose_files/compose_{num_workers}.yml"
    with open(filename, "w") as f:
        f.write(content)
    print(f"Generated {filename} with Master GPU support!")

# Generate for all combinations
for count in [5, 10, 20, 30, 40, 50]:
    generate_compose(count)