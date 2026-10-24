FROM python:3.12-slim-bookworm
ENV PYTHONDONTWRITEBYTECODE=1 PYTHONUNBUFFERED=1 PIP_NO_CACHE_DIR=1
WORKDIR /app
COPY backend/requirements.lock /app/requirements.lock
RUN pip install --timeout 180 --retries 10 --require-hashes -r requirements.lock
COPY backend/mindink /app/mindink
RUN useradd --uid 10001 --create-home mindink \
    && mkdir -p /data/vault /data/chroma /data/queue /data/books \
    && chown -R mindink:mindink /data
USER mindink
EXPOSE 8000
HEALTHCHECK --interval=30s --timeout=5s --start-period=30s CMD python -c "import os,urllib.request; urllib.request.urlopen('http://127.0.0.1:'+os.getenv('PORT','8000')+'/health', timeout=3)"
CMD ["python", "-m", "mindink"]
