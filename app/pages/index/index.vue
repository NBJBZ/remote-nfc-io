<template>
  <view class="page">
    <view class="topbar">
      <view class="dot" :class="mqttCls"></view>
      <text class="status">{{ mqttText }}</text>
      <text class="spacer"></text>
      <text class="relink" @click="reconnect">重连</text>
    </view>

    <view class="card">
      <view class="row">
        <text class="label">设备</text>
        <text class="value mono">{{ deviceId || '未发现' }}</text>
      </view>
      <view class="row">
        <text class="label">状态</text>
        <text class="value" :class="{ ok: online }">{{ online ? '在线 · 可读卡' : '离线 / 休眠中' }}</text>
      </view>
      <view class="row" v-if="state.ip">
        <text class="label">IP</text>
        <text class="value mono">{{ state.ip }}</text>
      </view>
      <view class="row" v-if="state.rssi">
        <text class="label">信号</text>
        <text class="value">{{ state.rssi }} dBm</text>
      </view>
      <view class="row">
        <text class="label">固件</text>
        <text class="value">{{ state.fw || '—' }}</text>
      </view>
    </view>

    <button class="primary" :disabled="!online" @click="doRead">
      {{ reading ? '等待贴卡…' : '读取 NFC 卡片' }}
    </button>
    <text class="hint">
      {{ online ? '把卡片靠近 RC522 天线，读到即自动回传。' : '设备休眠中：按一下设备上的按键唤醒，约 2 秒后上方变为「在线」。' }}
    </text>

    <view class="card" v-if="card">
      <view class="cardtitle">最新卡片</view>
      <view class="row">
        <text class="label">UID</text>
        <text class="value mono">{{ card.uid }}</text>
      </view>
      <view class="row">
        <text class="label">类型</text>
        <text class="value">{{ card.type }}</text>
      </view>
      <view class="row" v-if="card.url">
        <text class="label">网址</text>
        <text class="value mono">{{ card.url }}</text>
      </view>
      <view class="row" v-if="card.text">
        <text class="label">文本</text>
        <text class="value">{{ card.text }}</text>
      </view>
      <view class="row" v-if="!card.url && !card.text">
        <text class="label">内容</text>
        <text class="value">无 NDEF 内容（仅 UID）</text>
      </view>
      <view class="btns">
        <text class="chip" @click="copyUrl">复制网址</text>
        <text class="chip" @click="goWrite">写入新卡</text>
        <text class="chip" @click="saveCard">存记录</text>
      </view>
    </view>

    <view class="nav">
      <text class="navitem" @click="go('/pages/write/write')">写卡 / 记录</text>
      <text class="navitem" @click="go('/pages/setup/setup')">配网 / 设置</text>
    </view>
  </view>
</template>

<script>
import { connect, isOnline, getDeviceId, sendRead } from '@/utils/link.js'
import { pushCard } from '@/utils/config.js'

export default {
  data() {
    return {
      mqtt: 'idle',
      deviceId: '',
      online: false,
      state: {},
      card: null,
      reading: false,
      timer: null
    }
  },
  computed: {
    mqttText() {
      return {
        online: 'MQTT 已连接',
        connecting: 'MQTT 连接中…',
        closed: 'MQTT 已断开',
        error: 'MQTT 连接失败',
        idle: 'MQTT 未启动'
      }[this.mqtt] || this.mqtt
    },
    mqttCls() {
      return this.mqtt === 'online' ? 'dot-ok' : this.mqtt === 'connecting' ? 'dot-wait' : 'dot-bad'
    }
  },
  onShow() {
    this.sync()
    if (!isOnline()) connect()
  },
  onLoad() {
    uni.$on('mqtt:status', this.onStatus)
    uni.$on('device:state', this.onState)
    uni.$on('device:card', this.onCard)
  },
  onUnload() {
    uni.$off('mqtt:status', this.onStatus)
    uni.$off('device:state', this.onState)
    uni.$off('device:card', this.onCard)
    clearTimeout(this.timer)
  },
  methods: {
    sync() {
      this.deviceId = getDeviceId()
      this.online = !!this.state.online && isOnline()
    },
    onStatus(s) {
      this.mqtt = s === 'online' ? 'online' : s.indexOf('refused') === 0 ? 'error' : s
      if (s !== 'online') this.online = false
    },
    onState(st) {
      this.deviceId = st.id || this.deviceId
      this.state = st
      this.online = !!st.online && isOnline()
      if (!this.online) this.reading = false
    },
    onCard(c) {
      this.card = c
      this.reading = false
      uni.vibrateShort && uni.vibrateShort({})
    },
    reconnect() {
      connect()
    },
    doRead() {
      if (!sendRead()) {
        uni.showToast({ title: '设备不在线', icon: 'none' })
        return
      }
      this.reading = true
      clearTimeout(this.timer)
      this.timer = setTimeout(() => {
        this.reading = false
        uni.showToast({ title: '未读到卡片', icon: 'none' })
      }, 15000)
    },
    copyUrl() {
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
.topbar {
  display: flex;
  align-items: center;
  padding: 6rpx 4rpx 20rpx;
}

.dot {
  width: 16rpx;
  height: 16rpx;
  border-radius: 50%;
  margin-right: 14rpx;
  background: #6e7681;
}

.dot-ok {
  background: #3fb950;
  box-shadow: 0 0 12rpx #3fb950;
}

.dot-wait {
  background: #d29922;
}

.dot-bad {
  background: #f85149;
}

.status {
  font-size: 26rpx;
  color: #8b949e;
}

.spacer {
  flex: 1;
}

.relink {
  font-size: 26rpx;
  color: #2f81f7;
  padding: 4rpx 10rpx;
}

.cardtitle {
  font-size: 26rpx;
  color: #8b949e;
  margin-bottom: 10rpx;
}

.btns {
  display: flex;
  margin-top: 18rpx;
}

.chip {
  background: #21262d;
  color: #e6edf3;
  font-size: 25rpx;
  padding: 12rpx 24rpx;
  border-radius: 999rpx;
  margin-right: 16rpx;
}

.nav {
  display: flex;
  justify-content: space-between;
  margin-top: 26rpx;
}

.navitem {
  flex: 1;
  text-align: center;
  padding: 24rpx;
  background: #161b22;
  border: 1rpx solid #232b36;
  border-radius: 18rpx;
  color: #2f81f7;
  font-size: 27rpx;
  margin: 0 8rpx;
}
</style>
