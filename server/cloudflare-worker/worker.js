import { DurableObject } from "cloudflare:workers";

const MAX_MESSAGE_BYTES = 16 * 1024;
const ROOM_ID_PATTERN = /^[a-z0-9-]{3,48}$/;

function jsonResponse(value, init = {}) {
  const headers = new Headers(init.headers);
  headers.set("content-type", "application/json; charset=utf-8");
  headers.set("cache-control", "no-store");
  headers.set("access-control-allow-origin", "*");
  return new Response(JSON.stringify(value), { ...init, headers });
}

function roomIdFromPath(pathname) {
  const match = pathname.match(/^\/rooms\/([a-z0-9-]{3,48})(?:\/websocket)?$/);
  return match?.[1] ?? null;
}

export class RebelRoomDO extends DurableObject {
  constructor(ctx, env) {
    super(ctx, env);
    this.ctx.blockConcurrencyWhile(async () => {
      this.ctx.storage.sql.exec(`
        CREATE TABLE IF NOT EXISTS room_events (
          sequence INTEGER PRIMARY KEY AUTOINCREMENT,
          player_id TEXT NOT NULL,
          event_json TEXT NOT NULL,
          created_at INTEGER NOT NULL
        )
      `);
    });
  }

  async fetch(request) {
    const url = new URL(request.url);
    if (url.pathname.endsWith("/websocket")) {
      if (request.method !== "GET" || request.headers.get("upgrade")?.toLowerCase() !== "websocket") {
        return jsonResponse(
          { error: "expected a WebSocket upgrade" },
          { status: 426, headers: { upgrade: "websocket" } },
        );
      }

      const playerId = url.searchParams.get("player");
      if (!playerId || playerId.length > 64) {
        return jsonResponse({ error: "valid player query parameter required" }, { status: 400 });
      }

      const pair = new WebSocketPair();
      const [client, server] = Object.values(pair);
      this.ctx.acceptWebSocket(server, [`player:${playerId}`]);
      server.serializeAttachment({ playerId });
      server.send(JSON.stringify({
        type: "welcome",
        playerId,
        peers: this.ctx.getWebSockets().length,
      }));
      this.broadcast({ type: "player_joined", playerId }, server);
      return new Response(null, { status: 101, webSocket: client });
    }

    if (request.method === "GET") {
      return jsonResponse({
        room: url.pathname.split("/").filter(Boolean).at(-1),
        connectedPlayers: this.ctx.getWebSockets().length,
      });
    }
    return jsonResponse({ error: "method not allowed" }, { status: 405 });
  }

  async webSocketMessage(socket, message) {
    const byteLength = typeof message === "string"
      ? new TextEncoder().encode(message).byteLength
      : message.byteLength;
    if (byteLength > MAX_MESSAGE_BYTES) {
      socket.close(1009, "message exceeds 16 KiB");
      return;
    }

    let event;
    try {
      event = JSON.parse(typeof message === "string" ? message : new TextDecoder().decode(message));
    } catch {
      socket.send(JSON.stringify({ type: "error", code: "invalid_json" }));
      return;
    }
    if (!event || typeof event !== "object" || typeof event.type !== "string") {
      socket.send(JSON.stringify({ type: "error", code: "invalid_event" }));
      return;
    }

    const attachment = socket.deserializeAttachment() ?? {};
    const now = Date.now();
    if (now - Number(attachment.lastMessageAt ?? 0) < 25) {
      socket.send(JSON.stringify({ type: "error", code: "rate_limited" }));
      return;
    }
    if (event.type !== "state" ||
        !["x", "y", "z", "yaw", "health"].every((key) => Number.isFinite(event[key])) ||
        !Number.isInteger(event.weapon) ||
        Math.abs(event.x) > 1_000 ||
        Math.abs(event.y) > 1_000 ||
        Math.abs(event.z) > 1_000 ||
        Math.abs(event.yaw) > Math.PI * 4 ||
        event.health < 0 ||
        event.health > 1_000 ||
        event.weapon < 0 ||
        event.weapon > 4) {
      socket.send(JSON.stringify({ type: "error", code: "invalid_state" }));
      return;
    }
    const playerId = String(attachment.playerId ?? "unknown");
    socket.serializeAttachment({ playerId, lastMessageAt: now });
    const envelope = {
      type: "state",
      x: event.x,
      y: event.y,
      z: event.z,
      yaw: event.yaw,
      health: event.health,
      weapon: event.weapon,
      playerId,
      serverTime: now,
    };
    this.ctx.storage.sql.exec(
      "INSERT INTO room_events (player_id, event_json, created_at) VALUES (?, ?, ?)",
      playerId,
      JSON.stringify(envelope),
      envelope.serverTime,
    );
    this.ctx.storage.sql.exec(`
      DELETE FROM room_events
      WHERE sequence NOT IN (
        SELECT sequence FROM room_events ORDER BY sequence DESC LIMIT 256
      )
    `);
    this.broadcast(envelope);
  }

  async webSocketClose(socket, code, reason) {
    const attachment = socket.deserializeAttachment() ?? {};
    this.broadcast({
      type: "player_left",
      playerId: String(attachment.playerId ?? "unknown"),
      code,
      reason,
    }, socket);
  }

  async webSocketError(socket) {
    const attachment = socket.deserializeAttachment() ?? {};
    console.warn(JSON.stringify({
      event: "websocket_error",
      playerId: String(attachment.playerId ?? "unknown"),
    }));
  }

  broadcast(event, excludedSocket = null) {
    const payload = JSON.stringify(event);
    for (const peer of this.ctx.getWebSockets()) {
      if (peer === excludedSocket) continue;
      try {
        peer.send(payload);
      } catch (error) {
        console.warn(JSON.stringify({
          event: "broadcast_failed",
          error: error instanceof Error ? error.message : String(error),
        }));
      }
    }
  }
}

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    if (request.method === "OPTIONS") {
      return new Response(null, {
        status: 204,
        headers: {
          "access-control-allow-origin": "*",
          "access-control-allow-methods": "GET, OPTIONS",
          "access-control-allow-headers": "content-type",
          "access-control-max-age": "86400",
        },
      });
    }
    if (url.pathname === "/" || url.pathname === "/health") {
      return jsonResponse({
        service: "rebel-citizens-weur",
        version: "1.0.4",
        status: "ok",
        region: "Western Europe",
      });
    }

    const roomId = roomIdFromPath(url.pathname);
    if (!roomId || !ROOM_ID_PATTERN.test(roomId)) {
      return jsonResponse({ error: "room not found" }, { status: 404 });
    }
    const room = env.REBEL_ROOMS.getByName(roomId);
    return room.fetch(request);
  },
};
