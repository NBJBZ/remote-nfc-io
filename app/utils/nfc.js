/**
 * Android NFC 读写（uni-app App 平台，Native.js 实现）。
 *
 * 关键点：
 * 1. Ndef / NdefFormatable 在 android.nfc.tech 子包里，写错包名 importClass 会返回 null；
 * 2. 用 enableReaderMode 常驻读卡模式，系统就不会把标签派发给浏览器/其他 App（不会跳转）；
 * 3. 不能用 FLAG_READER_SKIP_NDEF_CHECK(0x80)，否则 Ndef 技术不会被枚举，写卡会失败；
 * 4. ReaderCallback 在 Java 线程，必须先切回 JS 线程再调用 Native.js。
 */

const FLAGS = 0x1 | 0x2 | 0x4 | 0x8 | 0x100 // NFC_A|B|F|V + 无系统提示音

const C = {
  adapter: 'android.nfc.NfcAdapter',
  record: 'android.nfc.NdefRecord',
  message: 'android.nfc.NdefMessage',
  ndef: 'android.nfc.tech.Ndef',
  formatable: 'android.nfc.tech.NdefFormatable',
  uri: 'android.net.Uri'
}

const URI_PREFIX = [
  '', 'http://www.', 'https://www.', 'http://', 'https://', 'tel:', 'mailto:',
  'ftp://anonymous:anonymous@', 'ftp://ftp.', 'ftps://', 'sftp://', 'smb://',
  'nfs://', 'ftp://', 'dav://', 'news:', 'telnet://', 'imap:', 'rtsp://',
  'urn:', 'pop:', 'sip:', 'sips:', 'tftp:', 'btspp://', 'btl2cap://',
  'btgoep://', 'tcpobex://', 'irdaobex://', 'file://', 'urn:epc:id:',
  'urn:epc:tag:', 'urn:epc:pat:', 'urn:epc:raw:', 'urn:epc:', 'urn:nfc:'
]

let adapter = null
let callback = null
let opened = false

const hasPlus = () => typeof plus !== 'undefined' && !!plus.android

function cls(name) {
  try {
    return plus.android.importClass(name) || null
  } catch (e) {
    return null
  }
}

function getAdapter() {
  if (adapter !== null) return adapter
  const A = cls(C.adapter)
  adapter = A ? A.getDefaultAdapter(plus.android.runtimeMainActivity()) : null
  return adapter
}

export function nfcSupported() {
  return hasPlus() && !!getAdapter()
}

export function nfcEnabled() {
  const a = getAdapter()
  try {
    return !!(a && a.isEnabled())
  } catch (e) {
    return false
  }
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

export function tagUid(tag) {
  try {
    return hex(toBytes(plus.android.invoke(tag, 'getId')))
  } catch (e) {
    return ''
  }
}

function parseRecord(rec) {
  const out = { tnf: 0, type: '', url: '', text: '', aar: '' }
  try {
    out.tnf = plus.android.invoke(rec, 'getTnf')
  } catch (e) {}
  out.type = utf8(toBytes(plus.android.invoke(rec, 'getType')))

  if (out.tnf === 1 && out.type === 'U') {
    try {
      const uri = plus.android.invoke(rec, 'toUri')
      const s = plus.android.invoke(uri, 'toString')
      if (s) out.url = String(s)
    } catch (e) {}
  }

  const payload = toBytes(plus.android.invoke(rec, 'getPayload'))
  if (out.tnf === 4 && out.type === 'android.com:pkg') {
    out.aar = utf8(payload).trim()            // AAR 记录：包名
  } else if (out.tnf === 1 && out.type === 'T' && payload.length) {
    out.text = utf8(payload.slice(1 + (payload[0] & 0x3f))).trim()
  } else if (!out.url && out.tnf === 1 && out.type === 'U' && payload.length) {
    out.url = (URI_PREFIX[payload[0] & 0x3f] || '') + utf8(payload.slice(1)).trim()
  } else if (!out.text && payload.length) {
    out.text = utf8(payload).replace(/\u0000+$/, '').trim()
  }
  return out
}

/** 读取贴上的标签 */
export function readTag(tag) {
  const res = { uid: tagUid(tag), type: '', url: '', text: '', records: [] }
  const Ndef = cls(C.ndef)
  if (!Ndef) return { ...res, error: 'Ndef 类加载失败' }

  try {
    res.type = String(plus.android.invoke(tag, 'getTechList'))
  } catch (e) {}

  const ndef = Ndef.get(tag)
  if (!ndef) return { ...res, error: '该标签没有 NDEF 内容（加密卡或未格式化）' }

  try {
    ndef.connect()
    const msg = plus.android.invoke(ndef, 'getNdefMessage')
    const recs = msg ? plus.android.invoke(msg, 'getRecords') : null
    const n = recs ? Number(plus.android.invoke(recs, 'length') || 0) : 0
    for (let i = 0; i < n; i++) {
      const p = parseRecord(plus.android.invoke(recs, i))
      res.records.push(p)
      if (!res.url && p.url) res.url = p.url
      if (!res.text && p.text) res.text = p.text
      if (!res.aar && p.aar) res.aar = p.aar
    }
  } catch (e) {
    res.error = '读取失败：' + (e.message || e)
  } finally {
    try {
      ndef.close()
    } catch (e) {}
  }
  return res
}

function mkRecord(url) {
  const R = cls(C.record)
  if (!R) throw new Error('NdefRecord 类加载失败')
  let rec = null
  try {
    rec = R.createUri(url)
  } catch (e) {}
  if (!rec) {
    const U = cls(C.uri)
    if (U) {
      try {
        rec = R.createUri(U.parse(url))
      } catch (e) {}
    }
  }
  if (!rec) throw new Error('构造 NDEF 记录失败，检查网址格式')
  return rec
}

/** AAR 记录：TNF_EXTERNAL_TYPE + android.com:pkg + 包名 */
function mkAar(pkg) {
  const R = cls(C.record)
  if (!R || !pkg) return null
  try {
    const r = R.createApplicationRecord(pkg)
    if (r) return r
  } catch (e) {}
  try {
    // 兜底：手工构造（TNF_EXTERNAL_TYPE = 4）
    const sPkg = plus.android.newObject('java.lang.String', [pkg])
    const sType = plus.android.newObject('java.lang.String', ['android.com:pkg'])
    const payload = plus.android.invoke(sPkg, 'getBytes')
    const type = plus.android.invoke(sType, 'getBytes')
    return new R(4, type, null, payload)
  } catch (e) {
    return null
  }
}

function mkMessage(records) {
  const M = cls(C.message)
  if (!M) throw new Error('NdefMessage 类加载失败')
  const arr = Array.isArray(records) ? records : [records]
  try {
    const m = plus.android.newObject(C.message, [arr])
    if (m) return m
  } catch (e) {}
  return new M(arr)
}

/** 写入标签：url + 可选 AAR 记录（合计两条，和原卡一致） */
export function writeUrl(tag, url, aarPkg) {
  const Ndef = cls(C.ndef)
  if (!Ndef) throw new Error('Ndef 类加载失败')

  const records = [mkRecord(url)]
  if (aarPkg) {
    const aar = mkAar(aarPkg)
    if (aar) records.push(aar)
  }

  const msg = mkMessage(records)
  let size = 0
  try {
    size = toBytes(plus.android.invoke(msg, 'toByteArray')).length
  } catch (e) {}

  const ndef = Ndef.get(tag)
  if (ndef) {
    ndef.connect()
    try {
      if (!plus.android.invoke(ndef, 'isWritable')) throw new Error('标签已锁定，不能写入')
      const max = Number(plus.android.invoke(ndef, 'getMaxSize') || 0)
      if (size && max && size > max) throw new Error(`内容超出容量（${size} > ${max} 字节）`)
      plus.android.invoke(ndef, 'writeNdefMessage', msg)
    } finally {
      try {
        ndef.close()
      } catch (e) {}
    }
    return true
  }

  const F = cls(C.formatable)
  const f = F ? F.get(tag) : null
  if (!f) throw new Error('该标签不支持 NDEF 写入（加密卡或只读卡）')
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

/**
 * 常驻读卡模式：页面打开即占用 NFC，系统不会再派发标签（不会跳浏览器）。
 * onTag(tag) 在 JS 线程被调用；返回 false 表示不处理。
 * onError(err) 可选。
 */
export function watch({ onTag, onError }) {
  if (!hasPlus()) throw new Error('仅 Android App 端支持 NFC')
  const a = getAdapter()
  if (!a) throw new Error('本机不支持 NFC')
  if (!a.isEnabled()) throw new Error('请先在系统设置中打开 NFC')
  if (opened) return

  const main = plus.android.runtimeMainActivity()
  callback = plus.android.implements('android.nfc.NfcAdapter$ReaderCallback', {
    onTagDiscovered: (tag) => {
      setTimeout(() => {
        try {
          onTag(tag)
        } catch (e) {
          if (onError) onError(e)
        }
      }, 20)
    }
  })
  a.enableReaderMode(main, callback, FLAGS, null)
  opened = true
}

export function unwatch() {
  if (!opened) return
  try {
    const a = getAdapter()
    if (a) a.disableReaderMode(plus.android.runtimeMainActivity())
  } catch (e) {}
  callback = null
  opened = false
}

/** 一次性会话：贴卡后自动关闭 */
export function startSession({ onTag, onError }) {
  return new Promise((resolve, reject) => {
    try {
      watch({
        onTag: (tag) => {
          let ret
          try {
            ret = onTag(tag)
          } catch (e) {
            unwatch()
            if (onError) onError(e)
            return reject(e instanceof Error ? e : new Error(String(e)))
          }
          unwatch()
          Promise.resolve(ret).then(resolve, reject)
        },
        onError: (e) => {
          unwatch()
          reject(e)
        }
      })
    } catch (e) {
      reject(e)
    }
  })
}
