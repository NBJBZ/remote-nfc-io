<template>
  <view class="page">
    <view class="topbar">
      <view class="dot" :class="connected ? 'dot-ok' : scanning ? 'dot-wait' : 'dot-bad'"></view>
      <text class="status">{{ connected ? '已连接 ' + name : scanning ? '扫描中…' : '未连接' }}</text>
      <text class="spacer"></text>
      <text class="relink" @click="reset">{{ connected ? '断开' : '重新扫描' }}</text>
    </view>

    <!-- 未连接：设备列表 -->
    <view class="card" v-if="!connected">
      <view class="cardtitle">附近的 NFC 读卡器</view>
      <view v-if="!devices.length" class="empty">
        {{ scanning ? '搜索中，请确认设备已按键唤醒（蓝灯慢闪）' : '点「开始扫描」查找设备' }}
      </view>
      <view v-for="d in devices" :key="d.deviceId" class="item" @click="pick(d)">
        <text class="devname">{{ d.name }}</text>
        <text class="devmac mono">{{ d.deviceId }}</text>
      </view>
      <button class="primary" :disabled="scanning" @click="scan">
        {{ scanning ? '扫描中…' : '开始扫描' }}
      </button>
    </view>

    <!-- 已连接 -->
    <view class="card" v-if="connected">
      <view class="row"><text class="label">设备</text><text class="value mono">{{ name }}</text></view>
      <view class="row"><text class="label">固件</text><text class="value">{{ fw || '—' }}</text></view>
      <view class="btns">
        <text class="chip" @click="doRead">读卡</text>
        <text class="chip" @click="doSleep">休眠</text>
        <text class="chip" @click="reset">断开</text>
      </view>
    </view>

    <view class="card" v-if="connected">
      <view class="cardtitle">{{ waiting ? '等待贴卡…（把卡放到 RC522 天线上）' : '读卡结果' }}</view>
      <template v-if="card">
        <view class="row"><text class="label">UID</text><text class="value mono">{{ card.uid }}</text></view>
        <view class="row"><text class="label">类型</text><text class="value">{{ card.type }}</text></view>
        <view class="row" v-if="card.url"><text class="label">网址</text><text class="value mono">{{ card.url }}</text></view>
        <view class="row" v-if="card.text"><text class="label">文本</text><text class="value">{{ card.text }}</text></view>
        <view class="row" v-if="!card.url && !card.text"><text class="label">内容</text><text class="value">无 NDEF 内容（仅 UID）</text></view>
        <view class="btns">
          <text class="chip" @click="copy">复制网址</text>
          <text class="chip" @click="goWrite">写入新卡</text>
          <text class="chip" @click="saveCard">存记录</text>
        </view>
      </template>
      <view v-else class="empty">{{ waiting ? '请把卡片靠近设备' : '还没有读到卡片' }}</view>
    </view>

    <view class="nav">
      <text class="navitem" @click="go('/pages/write/write')">写卡 / 记录</text>
      <text class="navitem" @click="go('/pages/setup/setup')">使用说明</text>
    </view>
  </view>
</template>

<script>
import { startScan, stopScan, connect, disconnect, isConnected, onLine, onState, cmd } from '@/utils/ble.js'
import { pushCard } from '@/utils/config.js'

export default {
  data() {
    return { scanning: false, devices: [], connected: false, name: '', fw: '', card: null, waiting: false, timer: null }
  },
  onLoad() {
    onLine(this.handleLine)
    onState((s) => {
      if (s === 'disconnected') {
        this.connected = false
        this.waiting = false
        uni.showToast({ title: '设备已断开', icon: 'none' })
      }
    })
  },
  onUnload() {
    stopScan()
    clearTimeout(this.timer)
  },
  methods: {
    handleLine(line) {
      if (line.indexOf('CARD ') === 0) {
        try {
          this.card = JSON.parse(line.slice(5))
        } catch (e) {
          return
        }
        this.waiting = false
        clearTimeout(this.timer)
        uni.vibrateShort && uni.vibrateShort({})
      } else if (line.indexOf('INFO ') === 0) {
        try {
          this.fw = JSON.parse(line.slice(5)).fw || ''
        } catch (e) {}
      } else if (line === 'BYE') {
        this.connected = false
      }
    },
    async scan() {
      this.devices = []
      this.scanning = true
      try {
        await startScan((d) => {
          if (!this.devices.some((x) => x.deviceId === d.deviceId)) this.devices.push(d)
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
      this.waiting = true
      cmd.read().catch((e) => uni.showToast({ title: e.message, icon: 'none' }))
      clearTimeout(this.timer)
      this.timer = setTimeout(() => {
        this.waiting = false
      }, 15000)
    },
    doSleep() {
      cmd.sleep().catch(() => {})
      this.connected = false
      uni.showToast({ title: '设备已休眠，按键唤醒', icon: 'none' })
    },
    async reset() {
      clearTimeout(this.timer)
      await disconnect()
      this.connected = false
      this.waiting = false
      this.card = null
      this.devices = []
      this.scanning = false
    },
    copy() {
      const t = this.card?.url || this.card?.text
      if (!t) return uni.showToast({ title: '没有可复制的内容', icon: 'none' })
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
    go(url) {
      uni.navigateTo({ url })
    }
  }
}
</script>

<style>
.topbar { display: flex; align-items: center; padding: 6rpx 4rpx 20rpx; }
.dot { width: 16rpx; height: 16rpx; border-radius: 50%; margin-right: 14rpx; background: #6e7681; }
.dot-ok { background: #3fb950; box-shadow: 0 0 12rpx #3fb950; }
.dot-wait { background: #d29922; }
.dot-bad { background: #f85149; }
.status { font-size: 26rpx; color: #8b949e; }
.spacer { flex: 1; }
.relink { font-size: 26rpx; color: #2f81f7; padding: 4rpx 10rpx; }
.cardtitle { font-size: 26rpx; color: #8b949e; margin-bottom: 12rpx; }
.item { border-top: 1rpx solid #1d242d; padding: 18rpx 0; }
.devname { font-size: 28rpx; color: #e6edf3; }
.devmac { display: block; color: #6e7681; font-size: 23rpx; margin-top: 4rpx; }
.empty { color: #6e7681; font-size: 25rpx; padding: 16rpx 0; }
.btns { display: flex; margin-top: 18rpx; }
.chip { background: #21262d; color: #e6edf3; font-size: 25rpx; padding: 12rpx 24rpx; border-radius: 999rpx; margin-right: 16rpx; }
.nav { display: flex; justify-content: space-between; margin-top: 26rpx; }
.navitem { flex: 1; text-align: center; padding: 24rpx; background: #161b22; border: 1rpx solid #232b36; border-radius: 18rpx; color: #2f81f7; font-size: 27rpx; margin: 0 8rpx; }
</style>
