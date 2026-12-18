/**
 * 极简 MQTT 3.1.1 客户端（QoS0）——零依赖，跑在 WebSocket 上。
 * App 端用原生 WebSocket（App-vue 页面可用），nvue/小程序回退 uni.connectSocket。
 */

const encoder = () => (typeof TextEncoder !== 'undefined' ? new TextEncoder() : null)
const decoder = () => (typeof TextDecoder !== 'undefined' ? new TextDecoder('utf-8') : null)

function str2u8(s) {
  const te = encoder()
  if (te) return te.encode(s)
  const out = []
  for (let i = 0; i < s.length; i++) {
    let c = s.charCodeAt(i)
    if (c < 0x80) out.push(c)
    else if (c < 0x800) out.push(0xc0 | (c >> 6), 0x80 | (c & 0x3f))
    else out.push(0xe0 | (c >> 12), 0x80 | ((c >> 6) & 0x3f), 0x80 | (c & 0x3f))
  }
  return new Uint8Array(out)
}

function u82str(u8) {
  const td = decoder()
  if (td) return td.decode(u8)
  let s = ''
  for (let i = 0; i < u8.length; i++) s += String.fromCharCode(u8[i])
  try {
    return decodeURIComponent(escape(s))
  } catch (e) {
    return s
  }
}

function cat(list) {
  const n = list.reduce((a, b) => a + b.length, 0)
  const out = new Uint8Array(n)
  let p = 0
  for (const a of list) {
    out.set(a, p)
    p += a.length
  }
  return out
}

// 带 2 字节长度前缀的 UTF-8 字符串
function mstr(s) {
  const b = str2u8(s)
  const out = new Uint8Array(b.length + 2)
  out[0] = b.length >> 8
  out[1] = b.length & 0xff
  out.set(b, 2)
  return out
}

function varint(n) {
  const out = []
  do {
    let d = n % 128
    n = Math.floor(n / 128)
    if (n > 0) d |= 0x80
    out.push(d)
  } while (n > 0)
  return new Uint8Array(out)
}

function packet(type, parts) {
  const body = cat(parts)
  return cat([new Uint8Array([type]), varint(body.length), body])
}

function toU8(data) {
  if (!data) return null
  if (data instanceof Uint8Array) return data
  if (data instanceof ArrayBuffer) return new Uint8Array(data)
  if (ArrayBuffer.isView(data)) return new Uint8Array(data.buffer, data.byteOffset, data.byteLength)
  if (typeof data === 'string') {
    const b = uni.base64ToArrayBuffer ? uni.base64ToArrayBuffer(data) : null
    return b ? new Uint8Array(b) : null
  }
  if (data.buffer instanceof ArrayBuffer) return new Uint8Array(data.buffer)
  return null
}

export default class MqttClient {
  constructor(opts = {}) {
    this.url = opts.url || ''
    this.clientId = opts.clientId || 'app-' + Math.random().toString(16).slice(2, 10)
    this.username = opts.username || ''
    this.password = opts.password || ''
    this.keepalive = opts.keepalive || 60
    this.onStatus = opts.onStatus || (() => {})
    this.onMessage = opts.onMessage || (() => {})
    this.onConnect = opts.onConnect || (() => {})
    this.buf = new Uint8Array(0)
    this.pid = 1
    this.alive = false
    this.closed = false
  }

  connect() {
    this.closed = false
    this.buf = new Uint8Array(0)
    this._open()
  }

  _open() {
    if (typeof WebSocket !== 'undefined') {
      const ws = new WebSocket(this.url, 'mqtt')
      ws.binaryType = 'arraybuffer'
      ws.onopen = () => this._send(this._connectPacket())
      ws.onmessage = (e) => this._feed(e.data)
      ws.onerror = () => this.onStatus('error')
      ws.onclose = () => {
        this.alive = false
        this.onStatus('closed')
      }
      this.ws = ws
    } else {
      const sock = uni.connectSocket({ url: this.url, protocols: ['mqtt'], complete: () => {} })
      sock.onOpen(() => this._send(this._connectPacket()))
      sock.onMessage((res) => this._feed(res.data))
      sock.onError(() => this.onStatus('error'))
      sock.onClose(() => {
        this.alive = false
        this.onStatus('closed')
      })
      this.sock = sock
    }
    clearInterval(this.timer)
    this.timer = setInterval(() => {
      if (this.alive) this._send(new Uint8Array([0xc0, 0]))
    }, (this.keepalive * 1000) / 2)
  }

  _send(u8) {
    try {
      if (this.ws && this.ws.readyState === 1) this.ws.send(u8)
      else if (this.sock) this.sock.send({ data: u8.buffer })
    } catch (e) {
      this.onStatus('error')
    }
  }

  _connectPacket() {
    let flags = 0x02
    if (this.username) flags |= 0x80
    if (this.password) flags |= 0x40
    const parts = [
      mstr('MQTT'),
      new Uint8Array([4, flags, this.keepalive >> 8, this.keepalive & 0xff]),
      mstr(this.clientId)
    ]
    if (this.username) parts.push(mstr(this.username))
    if (this.password) parts.push(mstr(this.password))
    return packet(0x10, parts)
  }

  subscribe(topic, qos = 0) {
    const id = this.pid++ & 0xffff
    this._send(packet(0x82, [new Uint8Array([id >> 8, id & 0xff]), mstr(topic), new Uint8Array([qos])]))
    return id
  }

  publish(topic, payload, retain = false) {
    this._send(packet(0x30 | (retain ? 1 : 0), [mstr(topic), str2u8(payload)]))
  }

  _feed(data) {
    const u8 = toU8(data)
    if (!u8 || !u8.length) return
    const merged = new Uint8Array(this.buf.length + u8.length)
    merged.set(this.buf)
    merged.set(u8, this.buf.length)
    this.buf = merged

    for (;;) {
      if (this.buf.length < 2) return
      let mul = 1
      let len = 0
      let i = 1
      let b = 0
      do {
        if (i >= this.buf.length) return
        b = this.buf[i++]
        len += (b & 0x7f) * mul
        mul *= 128
      } while (b & 0x80)
      if (this.buf.length < i + len) return
      const head = this.buf[0]
      const body = this.buf.slice(i, i + len)
      this.buf = this.buf.slice(i + len)
      this._handle(head, body)
    }
  }

  _handle(head, body) {
    const type = head >> 4
    if (type === 2) {
      const ok = body[1] === 0
      this.alive = ok
      this.onStatus(ok ? 'online' : 'refused(' + body[1] + ')')
      if (ok) this.onConnect()
    } else if (type === 3) {
      const tl = (body[0] << 8) | body[1]
      const topic = u82str(body.slice(2, 2 + tl))
      let off = 2 + tl
      if (((head >> 1) & 3) > 0) off += 2
      this.onMessage(topic, u82str(body.slice(off)))
    }
  }

  close() {
    this.closed = true
    clearInterval(this.timer)
    try {
      if (this.ws) {
        this._send(new Uint8Array([0xe0, 0]))
        this.ws.close()
      }
      if (this.sock) this.sock.close({})
    } catch (e) {}
    this.ws = null
    this.sock = null
    this.alive = false
  }
}
