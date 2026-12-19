// The Worker on a local port, with the test database and a fake Discord: for the desktop app's end-to-end test
// (app/test_community.py). Prints "listening <port>" once it's up. Not for real use.
import http from "node:http";
import worker from "../src/index.js";
import { env as makeEnv, fakeDiscord } from "./harness.mjs";

const users = {
  10001: { id: "10001", username: "nate", global_name: "Nate", avatar: null },
  20002: { id: "20002", username: "sam", global_name: "Sam", avatar: null },
  50005: { id: "50005", username: "outsider", global_name: null, avatar: null },
};
fakeDiscord(users, new Set(["10001", "20002"]));
const server = http.createServer(async (req, res) => {
  const chunks = [];
  for await (const c of req) chunks.push(c);
  const base = `http://127.0.0.1:${server.address().port}`;
  const env = globalThis.__env;
  const request = new Request(base + req.url, { method: req.method, headers: req.headers, body: chunks.length ? Buffer.concat(chunks) : undefined });
  const out = await worker.fetch(request, env);
  res.writeHead(out.status, Object.fromEntries(out.headers));
  res.end(Buffer.from(await out.arrayBuffer()));
});
server.listen(0, "127.0.0.1", () => {
  globalThis.__env = makeEnv({ PUBLIC_URL: `http://127.0.0.1:${server.address().port}` });
  console.log(`listening ${server.address().port}`);
});
