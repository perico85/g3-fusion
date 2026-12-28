import { describe, expect, it } from "vitest";
import {
  buildDvrDownloadUrl,
  discoverWirelessGoggles,
  extractHostIp,
  formatBytes,
  G3_PRESETS,
  presetMatches,
} from "./g3-companion";

describe("g3-companion helpers", () => {
  it("extracts host IP cleanly from host:port or falls back to hotspot IP", () => {
    expect(extractHostIp("192.168.4.1:4175")).toBe("192.168.4.1");
    expect(extractHostIp("192.168.1.99:4175")).toBe("192.168.1.99");
    expect(extractHostIp(null)).toBe("192.168.4.1");
    expect(extractHostIp("")).toBe("192.168.4.1");
  });

  it("formats clip sizes cleanly", () => {
    expect(formatBytes(512)).toBe("512 B");
    expect(formatBytes(2048)).toBe("2.0 KB");
    expect(formatBytes(15 * 1024 * 1024)).toBe("15.0 MB");
    expect(formatBytes(2.5 * 1024 * 1024 * 1024)).toBe("2.50 GB");
  });

  it("matches quick presets against live RPC settings", () => {
    const sim = G3_PRESETS.find((p) => p.id === "fpv_sim")!;
    expect(
      presetMatches(sim, {
        fps: 100,
        bitrate: "25M",
        stereo: false,
        head_tracking: true,
        no_letterbox: false,
      }),
    ).toBe(true);
    expect(
      presetMatches(sim, {
        fps: 60,
        bitrate: "25M",
        stereo: false,
        head_tracking: true,
        no_letterbox: false,
      }),
    ).toBe(false);
  });

  it("calls /api/session and /api/g3/discover with session token", async () => {
    const calls: string[] = [];
    const mockFetch = (async (input: RequestInfo | URL, init?: RequestInit) => {
      const url = String(input);
      calls.push(url);
      if (url === "/api/session") {
        return new Response(JSON.stringify({ token: "tok123" }), { status: 200 });
      }
      expect((init?.headers as Record<string, string>)["x-eyepiece-token"]).toBe("tok123");
      if (url.startsWith("/api/g3/dvr/ticket?")) {
        return new Response(
          JSON.stringify({ ticket: "abc123", url: "/api/g3/dvr/download?ticket=abc123" }),
          { status: 200 },
        );
      }
      return new Response(
        JSON.stringify({
          devices: [
            {
              name: "Goggles3",
              ip: "192.168.4.1",
              stream_port: 4175,
              http_port: 4178,
              host_port: "192.168.4.1:4175",
              source: "udp",
            },
          ],
        }),
        { status: 200 },
      );
    }) as typeof fetch;

    const devices = await discoverWirelessGoggles(mockFetch);
    expect(calls).toEqual(["/api/session", "/api/g3/discover"]);
    expect(devices).toHaveLength(1);
    expect(devices[0].host_port).toBe("192.168.4.1:4175");

    const dl = await buildDvrDownloadUrl("192.168.4.1", 2, 4178, mockFetch);
    expect(dl).toBe("/api/g3/dvr/download?ticket=abc123");
    expect(dl).not.toContain("token=");
  });
});
