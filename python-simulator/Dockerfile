FROM python:3.10-slim
RUN useradd --create-home --shell /bin/bash ohcra
WORKDIR /home/ohcra
COPY requirements.txt ./
RUN pip install --no-cache-dir -r requirements.txt
RUN mkdir results
RUN chmod 777 results
USER ohcra
COPY . .
CMD ["bash"]