FROM python:3.11-slim

ENV DEBIAN_FRONTEND=noninteractive
ENV PYTHONDONTWRITEBYTECODE=1
ENV PYTHONUNBUFFERED=1

RUN apt-get update && apt-get install -y \
    cmake \
    ninja-build \
    build-essential \
    libomp-dev \
    && rm -rf /var/lib/apt/lists/*

# Install pybind11 via pip so CMake gets the correct Python 3.11 config
RUN pip install --no-cache-dir pybind11

WORKDIR /app

COPY . .

# Install Python dependencies
RUN pip install --no-cache-dir -r requirements.txt

# Build C++ physics engine
RUN cmake -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DPython3_EXECUTABLE=$(which python3) \
    -Dpybind11_DIR=$(python3 -m pybind11 --cmakedir) \
    && cmake --build build --parallel

# Copy built .so into api directory
RUN find build -name "odin_engine*.so" -exec cp {} api/ \;

WORKDIR /app/api

EXPOSE 8000

CMD ["uvicorn", "main:app", "--host", "0.0.0.0", "--port", "8000", "--workers", "1"]
