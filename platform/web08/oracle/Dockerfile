FROM node:24-bookworm-slim
WORKDIR /app/web08
COPY web08/package*.json ./
RUN npm ci --omit=dev --ignore-scripts
COPY web08/ ./
COPY portal/ /app/portal/
USER node
CMD ["node","server.js"]
