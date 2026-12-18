<template>
  <view class="page">
    <view class="card">
      <view class="cardtitle">① 设备配网</view>
      <text class="step">1. 设备首次上电（或连不上 WiFi）会自动开热点</text>
      <text class="step">2. 手机 Wi-Fi 连接 <text class="mono">NFC-xxxxxx</text>，密码 <text class="mono">nfcsetup</text></text>
      <text class="step">3. 点下方按钮打开配置页，填 WiFi 与 MQTT，保存后设备自动重启</text>
      <button class="primary" @click="openPortal">打开配网页 192.168.4.1</button>
    </view>

    <view class="card">
      <view class="cardtitle">② 手机端 MQTT</view>
      <text class="fieldlabel">WebSocket 地址</text>
      <input class="input" v-model="broker" placeholder="wss://broker.emqx.io:8084/mqtt" />
      <text class="fieldlabel">用户名（可空）</text>
      <input class="input" v-model="user" />
      <text class="fieldlabel">密码（可空）</text>
      <input class="input" v-model="pass" password />
      <text class="fieldlabel">主题前缀（与设备一致）</text>
      <input class="input" v-model="base" placeholder="nfc" />
      <button class="primary" @click="save">保存并连接</button>
      <view class="row">
        <text class="label">连接</text>
        <text class="value" :class="{ ok: mqtt === 'online' }">{{ mqttText }}</text>
      </view>
      <view class="row">
        <text class="label">设备</text>
        <text class="value mono">{{ deviceId || '未发现' }}</text>
      </view>
      <view class="row">
        <text class="label">状态</text>
        <text class="value" :class="{ ok: online }">{{ online ? '在线' : '离线' }}</text>
      </view>
    </view>

    <view class="card">
      <view class="cardtitle">③ 设备控制</view>
      <button class="ghost wide" @click="awake">保持唤醒 10 分钟</button>
      <button class="ghost wide" @click="sleep">立即休眠</button>
    </view>

    <text class="hint">深睡后 MQTT 会掉线，按键唤醒设备即可再次在线；读卡时不必一直保持唤醒。</text>
  </view>
</template>

<script>
import { getCfg, setCfg } from '@/utils/config.js'
import { connect, isOnline, getDeviceId, sendAwake, sendSleep } from '@/utils/link.js'

export default {
  data() {
    return {
      broker: '',
      user: '',
      pass: '',
      base: 'nfc',
      mqtt: 'idle',
      deviceId: '',
      online: false
    }
  },
  computed: {
    mqttText() {
      return (
        {
          online: '已连接',
          connecting: '连接中…',
          closed: '已断开',
          error: '连接失败',
          idle: '未连接'
        }[this.mqtt] || this.mqtt
      )
    }
  },
  onLoad() {
    const c = getCfg()
    this.broker = c.broker
    this.user = c.user
    this.pass = c.pass
    this.base = c.base
    uni.$on('mqtt:status', this.onStatus)
    uni.$on('device:state', this.onState)
    if (!isOnline()) connect()
    this.deviceId = getDeviceId()
  },
  onUnload() {
    uni.$off('mqtt:status', this.onStatus)
    uni.$off('device:state', this.onState)
  },
  methods: {
    onStatus(s) {
      this.mqtt = s
    },
    onState(st) {
      this.deviceId = st.id
      this.online = !!st.online
    },
    openPortal() {
      if (typeof plus !== 'undefined') plus.runtime.openURL('http://192.168.4.1')
      else uni.showToast({ title: '浏览器打开 192.168.4.1', icon: 'none' })
    },
    save() {
      if (!/^wss?:\/\//i.test(this.broker)) return uni.showToast({ title: '地址需以 ws:// 或 wss:// 开头', icon: 'none' })
      setCfg({ broker: this.broker.trim(), user: this.user.trim(), pass: this.pass, base: this.base.trim() || 'nfc' })
      connect()
      uni.showToast({ title: '已保存，正在连接', icon: 'none' })
    },
    awake() {
      sendAwake(600) ? uni.showToast({ title: '已下发', icon: 'none' }) : uni.showToast({ title: '设备离线', icon: 'none' })
    },
    sleep() {
      sendSleep() ? uni.showToast({ title: '已下发', icon: 'none' }) : uni.showToast({ title: '设备离线', icon: 'none' })
    }
  }
}
</script>

<style>
.cardtitle {
  font-size: 28rpx;
  color: #e6edf3;
  font-weight: 600;
  margin-bottom: 16rpx;
}

.step {
  display: block;
  font-size: 25rpx;
  color: #8b949e;
  line-height: 1.7;
  margin-bottom: 6rpx;
}

.fieldlabel {
  display: block;
  font-size: 24rpx;
  color: #6e7681;
  margin: 14rpx 0 8rpx;
}

.input {
  background: #0d1117;
  border: 1rpx solid #2d3742;
  border-radius: 14rpx;
  padding: 20rpx 22rpx;
  font-size: 26rpx;
  color: #e6edf3;
}

.wide {
  width: 100%;
  margin-bottom: 14rpx;
  padding: 22rpx 0;
}
</style>
