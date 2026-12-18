<template>
  <view class="page">
    <view class="card">
      <view class="cardtitle">怎么用</view>
      <text class="step">1. 按一下设备按键 → 蓝灯慢闪，开始蓝牙广播</text>
      <text class="step">2. 首页点「开始扫描」，选择 NFC-xxxxxx 连接（无需配对码）</text>
      <text class="step">3. 把卡片贴到 RC522 天线上，App 自动显示 UID / 网址</text>
      <text class="step">4. 到「写卡 / 记录」把网址写进空白标签，或点「休眠」让设备立刻睡觉</text>
    </view>

    <view class="card">
      <view class="cardtitle">协议（供二次开发）</view>
      <text class="mono line">服务 FFE0 ／ 写入 FFE1 ／ 通知 FFE2</text>
      <text class="mono line">数据 = UTF-8 文本，'\n' 结尾分帧，每片 ≤18 字节</text>
      <text class="mono line">手机 → 设备：READ / INFO / SLEEP / PING</text>
      <text class="mono line">设备 → 手机：</text>
      <text class="mono line">  CARD {"uid":"04A1B2C3","type":"NTAG213","url":"https://.."}</text>
      <text class="mono line">  INFO {"id":"NFC-C3A1B2","fw":"1.1.0"}</text>
      <text class="mono line">  OK READ / PONG / ERR ... / BYE</text>
    </view>

    <view class="card">
      <view class="cardtitle">注意</view>
      <text class="step">· 设备不联网、不需要配网，也不经过任何服务器，数据只在手机与设备之间</text>
      <text class="step">· 断开连接 20 秒后设备自动深度休眠；要再用就按一下按键</text>
      <text class="step">· 写卡用的是手机 NFC，手机必须支持 NFC 且已打开</text>
      <text class="step">· RC522 只能 3.3V 供电，唤醒按键需 10k 上拉到 3.3V</text>
    </view>

    <view class="card">
      <view class="cardtitle">清除本地记录</view>
      <button class="ghost wide" @click="clear">清空历史卡片</button>
    </view>
  </view>
</template>

<script>
import { clearCards } from '@/utils/config.js'

export default {
  methods: {
    clear() {
      clearCards()
      uni.showToast({ title: '已清空', icon: 'success' })
    }
  }
}
</script>

<style>
.cardtitle { font-size: 28rpx; color: #e6edf3; font-weight: 600; margin-bottom: 16rpx; }
.step { display: block; font-size: 25rpx; color: #8b949e; line-height: 1.8; }
.line { display: block; font-size: 23rpx; color: #9aa4af; line-height: 1.7; }
.wide { width: 100%; padding: 22rpx 0; }
</style>
