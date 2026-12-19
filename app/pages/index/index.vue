<template>
  <view class="page">
    <!-- 顶栏 -->
    <view class="topbar">
      <view class="dot" :class="connected ? 'ok' : scanning ? 'wait' : 'bad'"></view>
      <text class="dev">{{ connected ? name : scanning ? '正在搜索…' : '未连接' }}</text>
      <text class="action" @click="reset">{{ connected ? '断开' : '重扫' }}</text>
    </view>

    <!-- 未连接：设备列表 -->
    <block v-if="!connected">
      <view class="card">
        <view class="cardhead">
          <text>附近设备</text>
          <text class="link" @click="onlyNfc = !onlyNfc">{{ onlyNfc ? '显示全部' : '只看 NFC' }}</text>
        </view>
        <view v-if="!list.length" class="empty">
          {{ scanning ? '搜索中，确认设备蓝灯在慢闪' : '点下方按钮开始搜索' }}
        </view>
        <view v-for="d in list" :key="d.deviceId" class="devrow" :class="{ target: d.isTarget }" @click="pick(d)">
          <view class="devleft">
            <text class="devname">{{ d.name || '未命名设备' }}</text>
            <text class="devmac mono">{{ d.deviceId }}</text>
          </view>
          <text class="rssi">{{ d.rssi === null ? '' : d.rssi + ' dBm' }}</text>
        </view>
        <button class="btn main" :disabled="scanning" @click="scan">{{ scanning ? '搜索中…' : '开始搜索' }}</button>
      </view>
      <text class="hint">列表为空 → 检查蓝牙权限 / 基座是否含蓝牙模块；有设备但没有 NFC → 设备未广播，重新上电。</text>
    </block>

    <!-- 已连接：读卡 -->
    <block v-else>
      <view class="card center">
        <view class="ring" :class="{ on: reading }" @click="doRead">
          <text class="ringtext">{{ reading ? '等待贴卡' : '读取卡片' }}</text>
        </view>
        <text class="sub">{{ reading ? '把卡片贴到设备天线，读到自动停止' : '点一下开始，不会一直扫描' }}</text>
      </view>

      <view class="card" v-if="card">
        <view class="cardhead"><text>读取结果</text><text class="link" @click="card = null">清除</text></view>
        <view class="kv"><text class="k">UID</text><text class="v mono selectable">{{ card.uid }}</text></view>
        <view class="kv"><text class="k">类型</text><text class="v">{{ typeText }}</text></view>
        <view class="kv" v-if="card.url"><text class="k">网址</text><text class="v mono selectable">{{ card.url }}</text></view>
        <view class="kv" v-if="card.text"><text class="k">文本</text><text class="v">{{ card.text }}</text></view>
        <view class="kv" v-if="card.locked"><text class="k">说明</text><text class="v warn">加密卡，只能读到 UID</text></view>
        <view class="btns">
          <text class="chip" @click="copy">复制</text>
          <text class="chip" @click="goWrite">写入新卡</text>
          <text class="chip" @click="saveCard">存记录</text>
        </view>
      </view>

      <view class="card" v-else>
        <text class="sub">还没有读到卡片</text>
      </view>
    </block>

    <view class="nav">
      <text class="navbtn" @click="go('/pages/write/write')">写卡 / 记录</text>
      <text class="navbtn" @click="go('/pages/setup/setup')">使用说明</text>
    </view>

    <view class="card" v-if="connected && logLines.length">
      <view class="cardhead">
        <text>设备日志</text>
        <text class="link" @click="logLines = []">清空</text>
      </view>
      <text v-for="(l, i) in logLines" :key="i" class="logline mono">{{ l }}</text>
    </view>
  </view>
</template>

<script>
import { startScan, stopScan, connect, disconnect, onLine, onState, cmd } from '@/utils/ble.js'
import { pushCard } from '@/utils/config.js'

export default {
  data() {
    return {
      scanning: false,
      devices: [],
      onlyNfc: true,
      connected: false,
      name: '',
      fw: '',
      card: null,
      reading: false,
      timer: null,
      logLines: []
    }
  },
  computed: {
    list() {
      const arr = this.onlyNfc ? this.devices.filter((d) => d.isTarget) : this.devices
      return [...arr].sort(
        (a, b) => (b.isTarget ? 1 : 0) - (a.isTarget ? 1 : 0) || (b.rssi || -999) - (a.rssi || -999)
      )
    },
    typeText() {
      if (!this.card) return ''
      if (this.card.type === 'UNKNOWN') return '未知类型（SAK ' + (this.card.sak || '?') + '）'
      return this.card.type || '—'
    }
  },
  onLoad() {
    onLine(this.handleLine)
    onState((s) => {
      if (s === 'disconnected') {
        this.connected = false
        this.reading = false
        clearTimeout(this.timer)
        uni.showToast({ title: '设备已断开', icon: 'none' })
      } else if (s === 'adapter-off') {
        this.scanning = false
        uni.showToast({ title: '系统蓝牙已关闭', icon: 'none' })
      }
    })
  },
  onUnload() {
    stopScan()
    clearTimeout(this.timer)
  },
  methods: {
    log(msg) {
      const d = new Date()
      const t = [d.getHours(), d.getMinutes(), d.getSeconds()]
        .map((n) => String(n).padStart(2, '0'))
        .join(':')
      this.logLines.unshift(t + ' ' + msg)
      if (this.logLines.length > 8) this.logLines.pop()
    },
    handleLine(line) {
      this.log(line)
      if (line.indexOf('CARD ') === 0) {
        try {
          this.card = JSON.parse(line.slice(5))
        } catch (e) {
          return
        }
        this.stopWait()
        uni.vibrateShort && uni.vibrateShort({})
      } else if (line.indexOf('INFO ') === 0) {
        try {
          this.fw = JSON.parse(line.slice(5)).fw || ''
        } catch (e) {}
      } else if (line === 'ERR NO_CARD') {
        this.stopWait()
        uni.showToast({ title: '没读到卡片，再试一次', icon: 'none' })
      } else if (line === 'BYE') {
        this.connected = false
        this.stopWait()
      }
    },
    stopWait() {
      this.reading = false
      clearTimeout(this.timer)
    },
    async scan() {
      this.devices = []
      this.scanning = true
      try {
        await startScan((d) => {
          const i = this.devices.findIndex((x) => x.deviceId === d.deviceId)
          if (i < 0) this.devices.push(d)
          else this.devices[i] = { ...this.devices[i], ...d, name: d.name || this.devices[i].name }
        })
      } catch (e) {
        this.scanning = false
        uni.showModal({ title: '蓝牙不可用', content: e.message, showCancel: false })
      }
    },
    async pick(d) {
      stopScan()
      this.scanning = false
      uni.showLoading({ title: '连接中' })
      try {
        await connect(d.deviceId)
        this.connected = true
        this.name = d.name
        this.card = null
        cmd.info()
      } catch (e) {
        uni.showModal({ title: '连接失败', content: e.message, showCancel: false })
      } finally {
        uni.hideLoading()
      }
    },
    doRead() {
      if (this.reading) return
      this.reading = true
      this.card = null
      cmd.read().catch((e) => {
        this.stopWait()
        uni.showToast({ title: e.message, icon: 'none' })
      })
      clearTimeout(this.timer)
      this.timer = setTimeout(() => this.stopWait(), 16000)
    },
    copy() {
      const t = this.card?.url || this.card?.text || this.card?.uid
      if (!t) return
      uni.setClipboardData({ data: t })
    },
    saveCard() {
      if (!this.card) return
      pushCard({ ...this.card, savedAt: Date.now() })
      uni.showToast({ title: '已保存', icon: 'success' })
    },
    goWrite() {
      if (this.card?.url) uni.setStorageSync('nfc_iot_draft', this.card.url)
      this.go('/pages/write/write')
    },
    async reset() {
      clearTimeout(this.timer)
      await disconnect()
      this.connected = false
      this.reading = false
      this.card = null
      this.devices = []
      this.scanning = false
    },
    go(url) {
      uni.navigateTo({ url })
    }
  }
}
</script>

<style>
.topbar {
  display: flex;
  align-items: center;
  padding: 8rpx 4rpx 24rpx;
}
.dot {
  width: 14rpx;
  height: 14rpx;
  border-radius: 50%;
  margin-right: 14rpx;
}
.dot.ok {
  background: #3fb950;
  box-shadow: 0 0 10rpx #3fb950;
}
.dot.wait {
  background: #d29922;
}
.dot.bad {
  background: #6e7681;
}
.dev {
  flex: 1;
  font-size: 27rpx;
  color: #c9d1d9;
}
.action {
  font-size: 26rpx;
  color: #2f81f7;
  padding: 8rpx 12rpx;
}
.cardhead {
  display: flex;
  justify-content: space-between;
  align-items: center;
  font-size: 26rpx;
  color: #8b949e;
  margin-bottom: 16rpx;
}
.link {
  color: #2f81f7;
  font-size: 24rpx;
}
.empty {
  color: #6e7681;
  font-size: 25rpx;
  padding: 20rpx 0 24rpx;
}
.devrow {
  display: flex;
  align-items: center;
  padding: 20rpx 0;
  border-top: 1rpx solid #1d242d;
}
.devrow.target .devname {
  color: #3fb950;
  font-weight: 600;
}
.devleft {
  flex: 1;
}
.devname {
  font-size: 28rpx;
  color: #e6edf3;
}
.devmac {
  display: block;
  font-size: 22rpx;
  color: #6e7681;
  margin-top: 4rpx;
}
.rssi {
  font-size: 22rpx;
  color: #6e7681;
}
.btn {
  border-radius: 16rpx;
  font-size: 30rpx;
  padding: 26rpx 0;
  margin-top: 24rpx;
}
.btn.main {
  background: #2f81f7;
  color: #fff;
  font-weight: 600;
}
.btn.main[disabled] {
  background: #21262d;
  color: #6e7681;
}
.center {
  display: flex;
  flex-direction: column;
  align-items: center;
  padding: 48rpx 26rpx;
}
.ring {
  width: 260rpx;
  height: 260rpx;
  border-radius: 50%;
  border: 2rpx solid #2f81f7;
  background: rgba(47, 129, 247, 0.08);
  display: flex;
  align-items: center;
  justify-content: center;
}
.ring.on {
  border-color: #3fb950;
  background: rgba(63, 185, 80, 0.12);
}
.ringtext {
  font-size: 30rpx;
  color: #e6edf3;
  font-weight: 600;
}
.sub {
  font-size: 24rpx;
  color: #8b949e;
  margin-top: 26rpx;
  text-align: center;
  line-height: 1.6;
}
.kv {
  display: flex;
  padding: 12rpx 0;
}
.k {
  width: 100rpx;
  flex-shrink: 0;
  font-size: 25rpx;
  color: #8b949e;
}
.v {
  flex: 1;
  font-size: 26rpx;
  color: #e6edf3;
  word-break: break-all;
}
.v.warn {
  color: #d29922;
}
.btns {
  display: flex;
  margin-top: 20rpx;
}
.chip {
  background: #21262d;
  color: #e6edf3;
  font-size: 25rpx;
  padding: 12rpx 26rpx;
  border-radius: 999rpx;
  margin-right: 16rpx;
}
.nav {
  display: flex;
  margin-top: 24rpx;
}
.navbtn {
  flex: 1;
  text-align: center;
  padding: 24rpx;
  background: #161b22;
  border: 1rpx solid #232b36;
  border-radius: 16rpx;
  color: #2f81f7;
  font-size: 27rpx;
  margin: 0 8rpx;
}
.logline {
  display: block;
  font-size: 22rpx;
  color: #7d8590;
  line-height: 1.6;
  word-break: break-all;
}
</style>
