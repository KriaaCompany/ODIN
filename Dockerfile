FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive
ENV PYTHONDONTWRITEBYTECODE=1
ENV PYTHONUNBUFFERED=1

RUN apt-get update && apt-get install -y \
    python3.11 \
    python3.11-dev \
    cmake \
    ninja-build \
    build-essential \
    libpython3.11-dev \
    libomp-dev \
    curl \
    git \
    && rm -rf /var/lib/apt/lists/*

# Bootstrap pip for Python 3.11 (ubuntu:22.04 intentionally breaks ensurepip for system Python)
RUN curl -sS https://bootstrap.pypa.io/get-pip.py | python3.11

# Install pybind11 via pip so CMake gets the correct Python 3.11 config
RUN python3.11 -m pip install --no-cache-dir pybind11

WORKDIR /app

COPY . .

# Install Python dependencies
RUN python3.11 -m pip install --no-cache-dir -r requirements.txt

# Remove any stale local build cache before configuring
RUN rm -rf build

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
