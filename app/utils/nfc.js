/**
 * Android NFC 读写（uni-app App 平台，Native.js 实现）。
 * iOS 无法通过 Native.js 操作 CoreNFC，需原生插件，故仅支持 Android。
 */

const FLAGS = 0x1 | 0x2 | 0x4 | 0x8 | 0x100 // NFC_A|B|F|V + 无系统提示音

const URI_PREFIX = [
  '',
  'http://www.',
  'https://www.',
  'http://',
  'https://',
  'tel:',
  'mailto:',
  'ftp://anonymous:anonymous@',
  'ftp://ftp.',
  'ftps://',
  'sftp://',
  'smb://',
  'nfs://',
  'ftp://',
  'dav://',
  'news:',
  'telnet://',
  'imap:',
  'rtsp://',
  'urn:',
  'pop:',
  'sip:',
  'sips:',
  'tftp://',
  'btspp://',
  'btl2cap://',
  'btgoep://',
  'tcpobex://',
  'irdaobex://',
  'file://',
  'urn:epc:id:',
  'urn:epc:tag:',
  'urn:epc:pat:',
  'urn:epc:raw:',
  'urn:epc:',
  'urn:nfc:'
]

let adapter = null
let callback = null
let opened = false

const hasPlus = () => typeof plus !== 'undefined' && !!plus.android

export function nfcSupported() {
  if (!hasPlus()) return false
  const a = getAdapter()
  return !!a
}

export function nfcEnabled() {
  const a = getAdapter()
  try {
    return !!(a && a.isEnabled())
  } catch (e) {
    return false
  }
}

function getAdapter() {
  if (adapter !== null) return adapter
  try {
    const NfcAdapter = plus.android.importClass('android.nfc.NfcAdapter')
    adapter = NfcAdapter.getDefaultAdapter(plus.android.runtimeMainActivity())
  } catch (e) {
    adapter = null
  }
  return adapter
}

function toBytes(x) {
  if (!x) return []
  if (x instanceof ArrayBuffer) return Array.from(new Uint8Array(x))
  if (ArrayBuffer.isView(x)) return Array.from(new Uint8Array(x.buffer, x.byteOffset, x.byteLength))
  if (Array.isArray(x)) return x.map((v) => v & 0xff)
  if (typeof x === 'string') {
    try {
      return Array.from(new Uint8Array(uni.base64ToArrayBuffer(x)))
    } catch (e) {
      return []
    }
  }
  const n = Number(x.length || 0)
  const out = []
  for (let i = 0; i < n; i++) out.push(x[i] & 0xff)
  return out
}

function utf8(bytes) {
  if (typeof TextDecoder !== 'undefined') return new TextDecoder('utf-8').decode(new Uint8Array(bytes))
  let s = ''
  for (let i = 0; i < bytes.length; i++) s += String.fromCharCode(bytes[i])
  try {
    return decodeURIComponent(escape(s))
  } catch (e) {
    return s
  }
}

const hex = (bytes) => bytes.map((b) => (b < 16 ? '0' : '') + b.toString(16)).join('').toUpperCase()

/** 解析一条 NDEF 记录 */
function parseRecord(rec) {
  const out = { tnf: 0, type: '', url: '', text: '' }
  try {
    out.tnf = plus.android.invoke(rec, 'getTnf')
  } catch (e) {}
  const typeBytes = toBytes(plus.android.invoke(rec, 'getType'))
  out.type = utf8(typeBytes)

  // URI 记录优先走系统 Uri 解析，最稳
  if (out.tnf === 1 && out.type === 'U') {
    try {
      const uri = plus.android.invoke(rec, 'toUri')
      const s = plus.android.invoke(uri, 'toString')
      if (s) out.url = String(s)
    } catch (e) {}
    if (!out.url) {
      const p = toBytes(plus.android.invoke(rec, 'getPayload'))
      if (p.length) out.url = (URI_PREFIX[p[0] & 0x3f] || '') + utf8(p.slice(1)).trim()
    }
    return out
  }

  const payload = toBytes(plus.android.invoke(rec, 'getPayload'))
  if (out.tnf === 1 && out.type === 'T' && payload.length) {
    const lang = payload[0] & 0x3f
    out.text = utf8(payload.slice(1 + lang)).trim()
  } else if (out.tnf === 1 && out.type === 'U' && payload.length) {
    out.url = (URI_PREFIX[payload[0] & 0x3f] || '') + utf8(payload.slice(1)).trim()
  } else if (payload.length) {
    out.text = utf8(payload).replace(/\u0000+$/, '').trim()
  }
  return out
}

/** 读取标签 UID */
export function tagUid(tag) {
  try {
    return hex(toBytes(plus.android.invoke(tag, 'getId')))
  } catch (e) {
    return ''
  }
}

/** 读取贴上的标签（需在 ReaderMode 回调里调用） */
export function readTag(tag) {
  const res = { uid: '', type: '', url: '', text: '', records: [] }
  try {
    res.uid = hex(toBytes(plus.android.invoke(tag, 'getId')))
    const tech = plus.android.invoke(tag, 'getTechList')
    const techList = toBytes(tech).length ? tech : tech
    try {
      const arr = plus.android.invoke(techList, 'length') ? techList : []
      res.type = Array.from(arr).join(',')
    } catch (e) {}
  } catch (e) {}

  try {
    const Ndef = plus.android.importClass('android.nfc.Ndef')
    const ndef = Ndef.get(tag)
    if (ndef) {
      ndef.connect()
      try {
        const msg = plus.android.invoke(ndef, 'getNdefMessage')
        const recs = msg ? plus.android.invoke(msg, 'getRecords') : null
        const n = recs ? Number(plus.android.invoke(recs, 'length') || recs.length || 0) : 0
        for (let i = 0; i < n; i++) {
          const r = plus.android.invoke(recs, i)
          const parsed = parseRecord(r)
          res.records.push(parsed)
          if (!res.url && parsed.url) res.url = parsed.url
          if (!res.text && parsed.text) res.text = parsed.text
        }
      } finally {
        try {
          ndef.close()
        } catch (e) {}
      }
    }
  } catch (e) {
    res.error = '读取失败：' + (e.message || e)
  }
  return res
}

/** 写入 URL 到标签（需在 ReaderMode 回调里调用） */
export function writeUrl(tag, url) {
  const NdefRecord = plus.android.importClass('android.nfc.NdefRecord')
  const record = NdefRecord.createUri(url)
  const msg = mkObject('android.nfc.NdefMessage', [record])

  const Ndef = plus.android.importClass('android.nfc.Ndef')
  const ndef = Ndef.get(tag)
  if (ndef) {
    ndef.connect()
    try {
      if (!plus.android.invoke(ndef, 'isWritable')) throw new Error('卡片已被锁定，无法写入')
      plus.android.invoke(ndef, 'writeNdefMessage', msg)
    } finally {
      try {
        ndef.close()
      } catch (e) {}
    }
    return true
  }

  const F = plus.android.importClass('android.nfc.NdefFormatable')
  const f = F.get(tag)
  if (!f) throw new Error('该卡片不支持 NDEF 格式')
  f.connect()
  try {
    plus.android.invoke(f, 'format', msg)
  } finally {
    try {
      f.close()
    } catch (e) {}
  }
  return true
}

function mkObject(cls, args) {
  try {
    return plus.android.newObject(cls, args)
  } catch (e) {
    const C = plus.android.importClass(cls)
    return new C(...args)
  }
}

/**
 * 打开一次性 NFC 会话：贴卡后回调 onTag(tag)，由调用方调用 readTag / writeUrl。
 * 结束后自动关闭，避免持续抢占 NFC。
 */
export function startSession({ onTag, onError, autoStop = true }) {
  return new Promise((resolve, reject) => {
    if (!hasPlus()) return reject(new Error('仅 Android App 端支持 NFC'))
    const a = getAdapter()
    if (!a) return reject(new Error('本机不支持 NFC'))
    if (!a.isEnabled()) return reject(new Error('请先在系统设置中打开 NFC'))
    stopSession()
    const main = plus.android.runtimeMainActivity()
    callback = plus.android.implements('android.nfc.NfcAdapter$ReaderCallback', {
      onTagDiscovered: (tag) => {
        if (autoStop) stopSession()
        try {
          const ret = onTag(tag)
          resolve(ret)
        } catch (e) {
          if (onError) onError(e)
          reject(e)
        }
      }
    })
    a.enableReaderMode(main, callback, FLAGS, null)
    opened = true
  })
}

export function stopSession() {
  if (!opened) return
  try {
    const a = getAdapter()
    if (a) a.disableReaderMode(plus.android.runtimeMainActivity())
  } catch (e) {}
  callback = null
  opened = false
}
