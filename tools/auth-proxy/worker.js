/**
 * 飞雪音乐账号服务（Cloudflare Worker + D1）
 *
 * 路由：
 *   POST /register  { email, password, invite }  → { token, email }
 *   POST /login     { email, password }          → { token, email }
 *   GET  /me        Authorization: Bearer <token> → { email, createdAt }
 *   POST /logout    Authorization: Bearer <token> → { ok: true }
 *   POST /admin/invites  X-Admin-Token: <ADMIN_TOKEN> { count?, days? } → { codes: [...] }
 *   GET  /health
 *
 * 密码：PBKDF2-SHA256（12 万次迭代，WebCrypto 内置，不落库明文）
 * 会话：随机 32 字节，存 sessions 表，30 天过期
 */

const PBKDF2_ITERATIONS = 120000;
const SESSION_TTL_SEC = 30 * 24 * 3600;
const MAX_BODY = 4096;

const JSON_HEADERS = {
  'content-type': 'application/json; charset=utf-8',
  'cache-control': 'no-store',
  'access-control-allow-origin': '*',
  'access-control-allow-headers': 'authorization,content-type,x-admin-token',
  'access-control-allow-methods': 'GET,POST,OPTIONS',
};

const json = (data, status = 200) =>
  new Response(JSON.stringify(data), { status, headers: JSON_HEADERS });

const err = (code, status = 400) => json({ error: code }, status);

const now = () => Math.floor(Date.now() / 1000);

const toHex = (buf) =>
  [...new Uint8Array(buf)].map((b) => b.toString(16).padStart(2, '0')).join('');

const fromHex = (hex) =>
  new Uint8Array(hex.match(/.{1,2}/g).map((b) => parseInt(b, 16)));

const randomHex = (bytes = 32) => {
  const buf = new Uint8Array(bytes);
  crypto.getRandomValues(buf);
  return toHex(buf);
};

async function hashPassword(password, saltHex, iterations = PBKDF2_ITERATIONS) {
  const key = await crypto.subtle.importKey('raw', new TextEncoder().encode(password),
                                            { name: 'PBKDF2' }, false, ['deriveBits']);
  const bits = await crypto.subtle.deriveBits(
    { name: 'PBKDF2', salt: fromHex(saltHex), iterations, hash: 'SHA-256' },
    key, 256);
  return toHex(bits);
}

const validEmail = (e) =>
  typeof e === 'string' && e.length >= 5 && e.length <= 190 &&
  /^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(e);

const validPassword = (p) => typeof p === 'string' && p.length >= 8 && p.length <= 128;

async function readJson(req) {
  const text = await req.text();
  if (text.length > MAX_BODY) return null;
  try { return JSON.parse(text || '{}'); } catch { return null; }
}

async function makeSession(env, userId, email) {
  const token = randomHex(32);
  await env.DB.prepare(
    'INSERT INTO sessions (token,user_id,email,created_at,expires_at) VALUES (?,?,?,?,?)'
  ).bind(token, userId, email, now(), now() + SESSION_TTL_SEC).run();
  return token;
}

async function authUser(req, env) {
  const h = req.headers.get('authorization') || '';
  if (!h.toLowerCase().startsWith('bearer ')) return null;
  const token = h.slice(7).trim();
  if (token.length < 32) return null;
  const row = await env.DB.prepare(
    'SELECT token,user_id,email,expires_at FROM sessions WHERE token = ?'
  ).bind(token).first();
  if (!row) return null;
  if (row.expires_at < now()) {
    await env.DB.prepare('DELETE FROM sessions WHERE token = ?').bind(token).run();
    return null;
  }
  return row;
}

export default {
  async fetch(req, env) {
    const url = new URL(req.url);
    const path = url.pathname.replace(/\/+$/, '') || '/';

    if (req.method === 'OPTIONS') return new Response(null, { status: 204, headers: JSON_HEADERS });

    if (path === '/health') return json({ ok: true, ts: now() });

    /* ---------------- 注册 ---------------- */
    if (path === '/register' && req.method === 'POST') {
      if (env.REGISTRATION_OPEN === '0') return err('registration_closed', 403);
      const body = await readJson(req);
      if (!body) return err('bad_request');
      const email = String(body.email || '').trim().toLowerCase();
      const password = String(body.password || '');
      const invite = String(body.invite || '').trim().toUpperCase();
      if (!validEmail(email)) return err('bad_email');
      if (!validPassword(password)) return err('weak_password');
      if (!invite) return err('invite_invalid');

      const inv = await env.DB.prepare(
        'SELECT code,expires_at,used_at FROM invites WHERE code = ?'
      ).bind(invite).first();
      if (!inv || inv.used_at) return err('invite_invalid', 403);
      if (inv.expires_at < now()) return err('invite_expired', 403);

      const exists = await env.DB.prepare('SELECT id FROM users WHERE email = ?')
        .bind(email).first();
      if (exists) return err('email_taken', 409);

      const salt = randomHex(16);
      const hash = await hashPassword(password, salt);
      const res = await env.DB.prepare(
        'INSERT INTO users (email,salt,hash,iterations,created_at) VALUES (?,?,?,?,?)'
      ).bind(email, salt, hash, PBKDF2_ITERATIONS, now()).run();
      const userId = res.meta.last_row_id;

      await env.DB.prepare('UPDATE invites SET used_at = ?, used_by = ? WHERE code = ?')
        .bind(now(), email, invite).run();

      const token = await makeSession(env, userId, email);
      return json({ token, email });
    }

    /* ---------------- 登录 ---------------- */
    if (path === '/login' && req.method === 'POST') {
      const body = await readJson(req);
      if (!body) return err('bad_request');
      const email = String(body.email || '').trim().toLowerCase();
      const password = String(body.password || '');
      if (!validEmail(email) || !password) return err('bad_credentials', 401);

      const user = await env.DB.prepare(
        'SELECT id,email,salt,hash,iterations FROM users WHERE email = ?'
      ).bind(email).first();
      if (!user) return err('bad_credentials', 401);

      const hash = await hashPassword(password, user.salt, user.iterations || PBKDF2_ITERATIONS);
      if (hash !== user.hash) return err('bad_credentials', 401);

      const token = await makeSession(env, user.id, user.email);
      return json({ token, email: user.email });
    }

    /* ---------------- 当前用户 ---------------- */
    if (path === '/me' && req.method === 'GET') {
      const s = await authUser(req, env);
      if (!s) return err('unauthorized', 401);
      const user = await env.DB.prepare('SELECT created_at FROM users WHERE id = ?')
        .bind(s.user_id).first();
      return json({ email: s.email, createdAt: user ? user.created_at : null });
    }

    if (path === '/logout' && req.method === 'POST') {
      const s = await authUser(req, env);
      if (s) await env.DB.prepare('DELETE FROM sessions WHERE token = ?').bind(s.token).run();
      return json({ ok: true });
    }

    /* ---------------- 管理：生成邀请码 ---------------- */
    if (path === '/admin/invites' && req.method === 'POST') {
      const adminToken = req.headers.get('x-admin-token') || '';
      if (!env.ADMIN_TOKEN || adminToken !== env.ADMIN_TOKEN) return err('forbidden', 403);
      const body = await readJson(req);
      const count = Math.min(Math.max(parseInt((body && body.count) || 1, 10) || 1, 1), 50);
      const days = Math.min(Math.max(parseInt((body && body.days) || 30, 10) || 30, 1), 3650);
      const codes = [];
      for (let i = 0; i < count; i++) {
        // 去掉易混字符 0/O/1/I，手抄不会错
        const code = randomHex(8).toUpperCase().replace(/[01OI]/g, 'A').match(/.{4}/g).join('-');
        await env.DB.prepare(
          'INSERT INTO invites (code,created_at,expires_at) VALUES (?,?,?)'
        ).bind(code, now(), now() + days * 86400).run();
        codes.push(code);
      }
      return json({ codes, days });
    }

    return err('not_found', 404);
  },
};
