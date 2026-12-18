<template>
  <view class="page">
    <view class="card">
      <view class="cardtitle">写入空白 NFC 标签</view>
      <input class="input" v-model="url" placeholder="https://example.com" placeholder-class="ph" />
      <button class="primary" :disabled="busy || !url" @click="doWrite">
        {{ busy ? '等待贴卡…' : '写入卡片' }}
      </button>
      <text class="hint">手机需支持 NFC 且已打开；把标签贴到手机 NFC 感应区，写入成功会震动。</text>
      <text class="link" @click="doReadPhone">改用手机读一张卡</text>
    </view>

    <view class="card" v-if="result">
      <view class="cardtitle">读取结果</view>
      <view class="row"><text class="label">UID</text><text class="value mono">{{ result.uid }}</text></view>
      <view class="row" v-if="result.url"><text class="label">网址</text><text class="value mono">{{ result.url }}</text></view>
      <view class="row" v-if="result.text"><text class="label">文本</text><text class="value">{{ result.text }}</text></view>
    </view>

    <view class="card">
      <view class="cardtitle">
        历史记录
        <text class="clear" @click="clear" v-if="cards.length">清空</text>
      </view>
      <view v-for="(c, i) in cards" :key="i" class="item" @click="use(c)">
        <text class="mono uid">{{ c.uid || 'N/A' }}</text>
        <text class="url">{{ c.url || c.text || '（无 NDEF 内容）' }}</text>
      </view>
      <view v-if="!cards.length" class="empty">还没有记录</view>
    </view>
  </view>
</template>

<script>
import { startSession, stopSession, readTag, writeUrl, tagUid } from '@/utils/nfc.js'
import { getCards, pushCard, clearCards } from '@/utils/config.js'

export default {
  data() {
    return {
      url: '',
      busy: false,
      result: null,
      cards: []
    }
  },
  onLoad() {
    const draft = uni.getStorageSync('nfc_iot_draft')
    if (draft) this.url = draft
    this.cards = getCards()
  },
  onUnload() {
    stopSession()
  },
  methods: {
    async doWrite() {
      const url = (this.url || '').trim()
      if (!/^https?:\/\//i.test(url)) return uni.showToast({ title: '请填 http/https 网址', icon: 'none' })
      this.busy = true
      try {
        const uid = await startSession({
          onTag: (tag) => {
            writeUrl(tag, url)
            return tagUid(tag)
          }
        })
        pushCard({ uid, url, type: 'NDEF', at: Date.now() })
        this.cards = getCards()
        uni.vibrateShort && uni.vibrateShort({})
        uni.showToast({ title: '写入成功', icon: 'success' })
      } catch (e) {
        uni.showModal({ title: '写入失败', content: e.message || String(e), showCancel: false })
      } finally {
        this.busy = false
      }
    },
    async doReadPhone() {
      this.busy = true
      try {
        const res = await startSession({ onTag: (tag) => readTag(tag) })
        this.result = res
        if (res.error) throw new Error(res.error)
        pushCard({ ...res, at: Date.now() })
        this.cards = getCards()
        uni.vibrateShort && uni.vibrateShort({})
      } catch (e) {
        uni.showModal({ title: '读取失败', content: e.message || String(e), showCancel: false })
      } finally {
        this.busy = false
      }
    },
    use(c) {
      if (c.url) this.url = c.url
      uni.setClipboardData({ data: c.url || c.text || c.uid })
    },
    clear() {
      clearCards()
      this.cards = []
    }
  }
}
</script>

<style>
.input {
  background: #0d1117;
  border: 1rpx solid #2d3742;
  border-radius: 16rpx;
  padding: 24rpx;
  font-size: 28rpx;
  color: #e6edf3;
  margin: 10rpx 0 22rpx;
}

.ph {
  color: #6e7681;
}

.link {
  display: block;
  color: #2f81f7;
  font-size: 26rpx;
  margin-top: 10rpx;
}

.cardtitle {
  font-size: 26rpx;
  color: #8b949e;
  margin-bottom: 14rpx;
}

.clear {
  color: #f85149;
  font-size: 24rpx;
  float: right;
}

.item {
  border-top: 1rpx solid #1d242d;
  padding: 18rpx 0;
}

.uid {
  display: block;
  color: #8b949e;
  font-size: 23rpx;
}

.url {
  display: block;
  font-size: 26rpx;
  color: #e6edf3;
  margin-top: 6rpx;
  word-break: break-all;
}

.empty {
  color: #6e7681;
  font-size: 25rpx;
  padding: 20rpx 0;
}
</style>
