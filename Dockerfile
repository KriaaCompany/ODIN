FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive
ENV PYTHONDONTWRITEBYTECODE=1
ENV PYTHONUNBUFFERED=1

RUN apt-get update && apt-get install -y \
    python3.11 \
    python3.11-dev \
    python3-pip \
    cmake \
    ninja-build \
    build-essential \
    pybind11-dev \
    libpython3.11-dev \
    libomp-dev \
    git \
    && rm -rf /var/lib/apt/lists/*

# Make python3.11 the default python3
RUN update-alternatives --install /usr/bin/python3 python3 /usr/bin/python3.11 1

WORKDIR /app

# Copy everything
COPY . .

# Build C++ physics engine
RUN cmake -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DPython3_EXECUTABLE=/usr/bin/python3.11 \
    && cmake --build build --parallel

# Copy built .so into api directory
RUN find build -name "odin_engine*.so" -exec cp {} api/ \;

# Install Python dependencies
RUN pip3 install --no-cache-dir -r requirements.txt

WORKDIR /app/api

EXPOSE 8000

CMD ["uvicorn", "main:app", "--host", "0.0.0.0", "--port", "8000", "--workers", "1"]
