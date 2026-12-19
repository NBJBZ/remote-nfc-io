const CFG_KEY = 'nfc_iot_cfg'
const CARD_KEY = 'nfc_iot_cards'

const DEFAULTS = {
  broker: 'wss://broker.emqx.io:8084/mqtt', // 旧 MQTT 版本遗留，BLE 版不再使用
  user: '',
  pass: '',
  base: 'nfc',
  useAar: true,                              // 写入时附加 Android Application Record
  aarPkg: 'com.eg.android.AlipayGphone'      // AAR 指向的包名（支付宝）
}

export function getCfg() {
  try {
    return { ...DEFAULTS, ...(uni.getStorageSync(CFG_KEY) || {}) }
  } catch (e) {
    return { ...DEFAULTS }
  }
}

export function setCfg(patch) {
  const next = { ...getCfg(), ...patch }
  uni.setStorageSync(CFG_KEY, next)
  return next
}

export function getCards() {
  try {
    return uni.getStorageSync(CARD_KEY) || []
  } catch (e) {
    return []
  }
}

export function pushCard(card) {
  const list = getCards().filter((c) => !(c.uid === card.uid && c.url === card.url))
  list.unshift(card)
  uni.setStorageSync(CARD_KEY, list.slice(0, 50))
  return list
}

export function clearCards() {
  uni.setStorageSync(CARD_KEY, [])
}
