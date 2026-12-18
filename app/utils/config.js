const CFG_KEY = 'nfc_iot_cfg'
const CARD_KEY = 'nfc_iot_cards'

const DEFAULTS = {
  broker: 'wss://broker.emqx.io:8084/mqtt', // 与固件同一 broker，WebSocket 端口
  user: '',
  pass: '',
  base: 'nfc'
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
