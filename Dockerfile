FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive
ENV PYTHONDONTWRITEBYTECODE=1
ENV PYTHONUNBUFFERED=1

RUN apt-get update && apt-get install -y \
    python3.11 \
    python3.11-dev \
    python3.11-venv \
    cmake \
    ninja-build \
    build-essential \
    libpython3.11-dev \
    libomp-dev \
    git \
    && rm -rf /var/lib/apt/lists/*

# Bootstrap pip for Python 3.11 (ubuntu:22.04 ships pip only for 3.10)
RUN python3.11 -m ensurepip --upgrade && python3.11 -m pip install --upgrade pip

# Install pybind11 via pip so CMake gets the correct Python 3.11 config
RUN python3.11 -m pip install --no-cache-dir pybind11

WORKDIR /app

COPY . .

# Install Python dependencies
RUN python3.11 -m pip install --no-cache-dir -r requirements.txt

# Build C++ physics engine
RUN cmake -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DPython3_EXECUTABLE=/usr/bin/python3.11 \
    -Dpybind11_DIR=$(python3.11 -m pybind11 --cmakedir) \
    && cmake --build build --parallel

# Copy built .so into api directory
RUN find build -name "odin_engine*.so" -exec cp {} api/ \;

WORKDIR /app/api

EXPOSE 8000

CMD ["python3.11", "-m", "uvicorn", "main:app", "--host", "0.0.0.0", "--port", "8000", "--workers", "1"]
