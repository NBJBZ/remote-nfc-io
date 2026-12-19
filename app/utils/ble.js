/**
 * BLE 链路：扫描 NFC-xxx 设备 → 连接 → 写命令 / 收通知。
 * 服务 FFE0 / 写入 FFE1 / 通知 FFE2，数据为 UTF-8 文本，行尾 '\n' 分帧。
 */

const SVC_HINT = 'FFE0'
const RX_HINT = 'FFE1'
const TX_HINT = 'FFE2'
const CHUNK = 18

let deviceId = ''
let ids = { service: '', rx: '', tx: '' }
let connected = false
let bytes = []
let lineCb = () => {}
let stateCb = () => {}
let listenersBound = false

const call = (fn, args = {}) =>
  new Promise((resolve, reject) =>
    fn({ ...args, success: resolve, fail: (e) => reject(new Error(e.errMsg || 'BLE 操作失败')) })
  )

function decode(u8) {
  if (typeof TextDecoder !== 'undefined') return new TextDecoder('utf-8').decode(u8)
  let s = ''
  for (let i = 0; i < u8.length; i++) s += String.fromCharCode(u8[i])
  try {
    return decodeURIComponent(escape(s))
  } catch (e) {
    return s
  }
}

function encode(str) {
  if (typeof TextEncoder !== 'undefined') return new TextEncoder().encode(str)
  const out = []
  for (let i = 0; i < str.length; i++) {
    const c = str.charCodeAt(i)
    if (c < 0x80) out.push(c)
    else if (c < 0x800) out.push(0xc0 | (c >> 6), 0x80 | (c & 0x3f))
    else out.push(0xe0 | (c >> 12), 0x80 | ((c >> 6) & 0x3f), 0x80 | (c & 0x3f))
  }
  return new Uint8Array(out)
}

function bindListeners() {
  if (listenersBound) return
  listenersBound = true
  uni.onBLECharacteristicValueChange((res) => {
    if (res.deviceId !== deviceId) return
    const v = res.value
    const u8 = v instanceof ArrayBuffer ? new Uint8Array(v) : new Uint8Array(v.buffer || v)
    for (let i = 0; i < u8.length; i++) bytes.push(u8[i])
    let idx
    while ((idx = bytes.indexOf(10)) >= 0) {
      const line = decode(new Uint8Array(bytes.slice(0, idx))).trim()
      bytes = bytes.slice(idx + 1)
      if (line) lineCb(line)
    }
  })
  uni.onBLEConnectionStateChange((res) => {
    if (res.deviceId !== deviceId) return
    connected = !!res.connected
    if (!connected) stateCb('disconnected')
  })
}

export function onLine(cb) {
  lineCb = cb
}
export function onState(cb) {
  stateCb = cb
}
export const isConnected = () => connected

export function initAdapter() {
  return call(uni.openBluetoothAdapter)
}

export async function startScan(onFound) {
  await initAdapter()
  bindListeners()
  uni.onBluetoothAdapterStateChange((res) => {
    stateCb(res.available ? 'adapter-on' : 'adapter-off')
  })
  // 不过滤名字：先看能不能收到任何设备，再谈连接
  uni.onBluetoothDeviceFound((res) => {
    ;(res.devices || []).forEach((d) => {
      const name = d.name || d.localName || ''
      onFound({
        deviceId: d.deviceId,
        name: name,
        rssi: typeof d.RSSI === 'number' ? d.RSSI : null,
        isTarget: /^NFC-/i.test(name)
      })
    })
  })
  await call(uni.startBluetoothDevicesDiscovery, { allowDuplicatesKey: true })
}

export function stopScan() {
  uni.stopBluetoothDevicesDiscovery({})
}

export async function connect(id) {
  await call(uni.createBLEConnection, { deviceId: id, timeout: 12000 })
  deviceId = id
  bindListeners()
  if (uni.setBLEMTU) uni.setBLEMTU({ deviceId: id, mtu: 185 })

  const { services } = await call(uni.getBLEDeviceServices, { deviceId: id })
  const svc = services.find((s) => s.uuid.toUpperCase().indexOf(SVC_HINT) >= 0)
  if (!svc) throw new Error('没有找到 NFC 服务，确认固件版本与 16 位 UUID 配置')

  const { characteristics } = await call(uni.getBLEDeviceCharacteristics, {
    deviceId: id,
    serviceId: svc.uuid
  })
  const rx = characteristics.find((c) => c.uuid.toUpperCase().indexOf(RX_HINT) >= 0)
  const tx = characteristics.find((c) => c.uuid.toUpperCase().indexOf(TX_HINT) >= 0)
  if (!rx || !tx) throw new Error('特征值不匹配')

  ids = { service: svc.uuid, rx: rx.uuid, tx: tx.uuid }
  await call(uni.notifyBLECharacteristicValueChange, {
    deviceId: id,
    serviceId: ids.service,
    characteristicId: ids.tx,
    state: true
  })
  connected = true
  bytes = []
  stateCb('connected')
  return id
}

export async function disconnect() {
  if (!deviceId) return
  try {
    await call(uni.closeBLEConnection, { deviceId })
  } catch (e) {}
  connected = false
  deviceId = ''
  bytes = []
}

export async function send(cmd) {
  if (!connected) throw new Error('未连接设备')
  const data = encode(cmd)
  for (let i = 0; i < data.length; i += CHUNK) {
    const slice = data.slice(i, Math.min(i + CHUNK, data.length))
    await call(uni.writeBLECharacteristicValue, {
      deviceId,
      serviceId: ids.service,
      characteristicId: ids.rx,
      value: slice.buffer
    })
  }
}

export const cmd = {
  read: () => send('READ'),
  info: () => send('INFO'),
  sleep: () => send('SLEEP'),
  ping: () => send('PING')
}
