import MqttClient from './mqtt'
import { getCfg } from './config'

let client = null
let retryTimer = null
let deviceId = ''
let manualClose = false

export function getDeviceId() {
  return deviceId
}

export function isOnline() {
  return !!(client && client.alive)
}

export function connect() {
  const cfg = getCfg()
  close()
  manualClose = false
  client = new MqttClient({
    url: cfg.broker,
    username: cfg.user,
    password: cfg.pass,
    onStatus: (s) => {
      uni.$emit('mqtt:status', s)
      if (s === 'closed' || s === 'error') scheduleRetry()
    },
    onConnect: () => {
      client.subscribe(`${cfg.base}/+/state`)
      client.subscribe(`${cfg.base}/+/card`)
    },
    onMessage: (topic, payload) => {
      const parts = topic.split('/')
      const leaf = parts[parts.length - 1]
      let data
      try {
        data = JSON.parse(payload)
      } catch (e) {
        return
      }
      if (leaf === 'state') {
        if (data.online) deviceId = parts[1]
        uni.$emit('device:state', { id: parts[1], ...data })
      } else if (leaf === 'card') {
        deviceId = parts[1]
        uni.$emit('device:card', { id: parts[1], at: Date.now(), ...data })
      }
    }
  })
  client.connect()
}

function scheduleRetry() {
  if (manualClose) return
  clearTimeout(retryTimer)
  retryTimer = setTimeout(() => {
    if (!isOnline()) connect()
  }, 6000)
}

export function close() {
  manualClose = true
  clearTimeout(retryTimer)
  if (client) client.close()
  client = null
  deviceId = ''
}

export function publishCmd(cmd, extra = {}) {
  if (!client || !client.alive || !deviceId) return false
  client.publish(`${getCfg().base}/${deviceId}/cmd`, JSON.stringify({ cmd, ...extra }))
  return true
}

export function sendRead() {
  return publishCmd('read')
}

export function sendSleep() {
  return publishCmd('sleep')
}

export function sendAwake(sec = 600) {
  return publishCmd('awake', { sec })
}
