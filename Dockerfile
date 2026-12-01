
FROM python:3.10-slim

ENV DEBIAN_FRONTEND=noninteractive
ENV DENO_INSTALL="/root/.deno"
ENV PATH="${DENO_INSTALL}/bin:/usr/bin:/usr/local/bin:${PATH}"

RUN apt-get update && \
    apt-get install -y --no-install-recommends \
    build-essential \
    ffmpeg \
    unzip \
    curl \
    git && \
    ffmpeg -version && \
    ffprobe -version && \
    apt-get clean && \
    rm -rf /var/lib/apt/lists/*

RUN curl -fsSL https://deno.land/install.sh | sh

WORKDIR /app

COPY requirements.txt ./

RUN python -m pip install --upgrade pip && \
    python -m pip install --no-cache-dir --prefer-binary -r requirements.txt

COPY . .

EXPOSE 10000

CMD ["python", "main.py"]
