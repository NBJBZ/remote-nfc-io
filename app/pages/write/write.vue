<template>
  <view class="page">
    <view class="statusbar">
      <view class="dot" :class="watching ? 'ok' : 'bad'"></view>
      <text class="st">{{ watching ? 'NFC 监听已开启（靠近只读，不会跳转）' : 'NFC 未开启' }}</text>
      <text class="link" @click="toggleWatch">{{ watching ? '关闭' : '开启' }}</text>
    </view>

    <view class="card">
      <view class="cardhead">写入空白标签</view>
      <textarea class="input" v-model="url" placeholder="https://example.com" placeholder-class="ph" auto-height />
      <view class="tools">
        <text class="chip" @click="paste">粘贴</text>
        <text class="chip" @click="url = ''">清空</text>
        <text class="chip" @click="armRead">读标签</text>
      </view>
      <view class="aar">
        <switch :checked="useAar" color="#2f81f7" style="transform: scale(0.75)" @change="onAar" />
        <view class="aarright">
          <text class="aarlabel">附加 AAR 记录（与网址组成两条记录，可直接拉起 App）</text>
          <input class="aarinput mono" v-model="aarPkg" @blur="saveAar" placeholder="com.eg.android.AlipayGphone" />
        </view>
      </view>
      <button class="btn main" :class="{ armed: armed === 'write' }" @click="doWrite">
        {{ armed === 'write' ? '请把标签贴到手机背面…' : '写入 NFC 标签' }}
      </button>
      <text class="tel">支持 NTAG213/215/216 等 NDEF 标签；加密门禁卡、支付宝卡写不了。</text>
    </view>

    <view class="card" v-if="result">
      <view class="cardhead">
        <text>结果</text>
        <text class="link" @click="result = null">清除</text>
      </view>
      <view class="kv"><text class="k">UID</text><text class="v mono selectable">{{ result.uid || '—' }}</text></view>
      <view class="kv" v-if="result.url"><text class="k">网址</text><text class="v mono">{{ result.url }}</text></view>
      <view class="kv" v-if="result.text"><text class="k">文本</text><text class="v">{{ result.text }}</text></view>
      <view class="kv" v-if="result.records && result.records.length">
        <text class="k">记录</text>
        <text class="v">{{ result.records.length }} 条{{ result.aar ? '（AAR: ' + result.aar + '）' : '' }}</text>
      </view>
      <view class="kv" v-if="result.error"><text class="k">提示</text><text class="v warn">{{ result.error }}</text></view>
      <view class="btns" v-if="result.url">
        <text class="chip" @click="fill(result)">用作待写入</text>
        <text class="chip" @click="copy(result)">复制</text>
      </view>
    </view>

    <view class="card">
      <view class="cardhead">
        <text>历史记录（{{ cards.length }}）</text>
        <text class="link" v-if="cards.length" @click="clearAll">清空</text>
      </view>
      <view v-if="!cards.length" class="empty">还没有记录</view>
      <view v-for="(c, i) in cards" :key="i" class="item" @click="fill(c)">
        <text class="uid mono">{{ c.uid || 'N/A' }}</text>
        <text class="content">{{ c.url || c.text || '（无 NDEF 内容）' }}</text>
      </view>
    </view>

    <text class="hint">手机 NFC 开关必须打开；标签贴在后置摄像头附近，保持 2 秒不动。</text>
  </view>
</template>

<script>
import { watch, unwatch, readTag, writeUrl, tagUid } from '@/utils/nfc.js'
import { getCards, pushCard, clearCards, getCfg, setCfg } from '@/utils/config.js'

export default {
  data() {
    const cfg = getCfg()
    return {
      url: '',
      watching: false,
      armed: '',
      pendingUrl: '',
      result: null,
      cards: [],
      useAar: cfg.useAar !== false,
      aarPkg: cfg.aarPkg || 'com.eg.android.AlipayGphone',
      seen: { uid: '', at: 0 }
    }
  },
  onLoad() {
    const draft = uni.getStorageSync('nfc_iot_draft')
    if (draft) this.url = draft
  },
  onShow() {
    this.cards = getCards()
    this.startWatch()
  },
  onHide() {
    this.stopWatch()
  },
  onUnload() {
    this.stopWatch()
  },
  methods: {
    startWatch() {
      if (this.watching) return
      try {
        watch({ onTag: (tag) => this.onTag(tag), onError: (e) => this.fail(e) })
        this.watching = true
      } catch (e) {
        this.watching = false
        this.fail(e)
      }
    },
    stopWatch() {
      unwatch()
      this.watching = false
      this.armed = ''
    },
    toggleWatch() {
      if (this.watching) this.stopWatch()
      else this.startWatch()
    },
    onTag(tag) {
      const uid = tagUid(tag)
      const now = Date.now()
      if (uid && uid === this.seen.uid && now - this.seen.at < 1500) return
      this.seen = { uid, at: now }

      if (this.armed === 'write') {
        try {
          const aar = this.useAar ? (this.aarPkg || '').trim() : ''
          writeUrl(tag, this.pendingUrl, aar)
          pushCard({ uid, url: this.pendingUrl, aar, type: 'NDEF', at: Date.now() })
          this.cards = getCards()
          this.result = { uid, url: this.pendingUrl, aar, records: aar ? [{}, {}] : [{}] }
          this.armed = ''
          uni.vibrateShort && uni.vibrateShort({})
          uni.showToast({ title: '写入成功', icon: 'success' })
        } catch (e) {
          this.armed = ''
          this.fail(e)
        }
      } else if (this.armed === 'read') {
        this.armed = ''
        const res = readTag(tag)
        this.result = res
        if (res.url || res.text) {
          pushCard({ ...res, at: Date.now() })
          this.cards = getCards()
        }
        if (res.error) uni.showModal({ title: '读取提示', content: res.error, showCancel: false })
        else uni.vibrateShort && uni.vibrateShort({})
      } else {
        uni.showToast({ title: '检测到标签 ' + (uid || ''), icon: 'none' })
      }
    },
    doWrite() {
      const url = (this.url || '').trim()
      if (!/^https?:\/\//i.test(url)) return uni.showToast({ title: '请填 http/https 网址', icon: 'none' })
      if (!this.watching) this.startWatch()
      if (!this.watching) return
      this.pendingUrl = url
      this.armed = 'write'
      uni.showToast({ title: '把标签贴到手机背面', icon: 'none', duration: 2500 })
    },
    armRead() {
      if (!this.watching) this.startWatch()
      if (!this.watching) return
      this.armed = 'read'
      uni.showToast({ title: '把标签贴到手机背面', icon: 'none', duration: 2500 })
    },
    fail(e) {
      const msg = e.message || String(e)
      this.result = { error: msg }
      uni.showModal({ title: 'NFC 操作失败', content: msg, showCancel: false })
    },
    paste() {
      uni.getClipboardData({
        success: (res) => {
          if (res.data) this.url = res.data.trim()
        }
      })
    },
    onAar(e) {
      this.useAar = !!e.detail.value
      setCfg({ useAar: this.useAar })
    },
    saveAar() {
      const pkg = (this.aarPkg || '').trim()
      if (!pkg) return
      setCfg({ aarPkg: pkg })
    },
    fill(c) {
      if (c.url) {
        this.url = c.url
        uni.showToast({ title: '已填入', icon: 'none' })
      } else if (c.text) {
        this.url = c.text
      } else {
        uni.showToast({ title: '该记录没有可写入的内容', icon: 'none' })
      }
    },
    copy(c) {
      const t = c.url || c.text || c.uid
      if (t) uni.setClipboardData({ data: t })
    },
    clearAll() {
      clearCards()
      this.cards = []
    }
  }
}
</script>

<style>
.statusbar {
  display: flex;
  align-items: center;
  padding: 8rpx 4rpx 22rpx;
}
.dot {
  width: 14rpx;
  height: 14rpx;
  border-radius: 50%;
  margin-right: 12rpx;
}
.dot.ok {
  background: #3fb950;
  box-shadow: 0 0 10rpx #3fb950;
}
.dot.bad {
  background: #6e7681;
}
.st {
  flex: 1;
  font-size: 24rpx;
  color: #8b949e;
}
.link {
  color: #2f81f7;
  font-size: 24rpx;
  padding: 4rpx 10rpx;
}
.cardhead {
  display: flex;
  justify-content: space-between;
  align-items: center;
  font-size: 27rpx;
  color: #c9d1d9;
  font-weight: 600;
  margin-bottom: 18rpx;
}
.input {
  width: 100%;
  min-height: 120rpx;
  background: #0d1117;
  border: 1rpx solid #2d3742;
  border-radius: 14rpx;
  padding: 22rpx;
  font-size: 27rpx;
  color: #e6edf3;
  box-sizing: border-box;
}
.ph {
  color: #6e7681;
}
.tools {
  display: flex;
  margin-top: 16rpx;
}
.aar {
  display: flex;
  align-items: center;
  margin-top: 18rpx;
  padding-top: 18rpx;
  border-top: 1rpx solid #1d242d;
}
.aarright {
  flex: 1;
  margin-left: 8rpx;
}
.aarlabel {
  display: block;
  font-size: 22rpx;
  color: #8b949e;
  line-height: 1.5;
}
.aarinput {
  margin-top: 10rpx;
  background: #0d1117;
  border: 1rpx solid #2d3742;
  border-radius: 10rpx;
  padding: 12rpx 16rpx;
  font-size: 22rpx;
  color: #e6edf3;
}
.chip {
  background: #21262d;
  color: #e6edf3;
  font-size: 24rpx;
  padding: 10rpx 24rpx;
  border-radius: 999rpx;
  margin-right: 14rpx;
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
.btn.main.armed {
  background: #238636;
}
.tel {
  display: block;
  font-size: 22rpx;
  color: #6e7681;
  margin-top: 16rpx;
  line-height: 1.6;
}
.kv {
  display: flex;
  padding: 10rpx 0;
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
  margin-top: 18rpx;
}
.empty {
  color: #6e7681;
  font-size: 25rpx;
  padding: 14rpx 0;
}
.item {
  border-top: 1rpx solid #1d242d;
  padding: 18rpx 0;
}
.uid {
  display: block;
  color: #6e7681;
  font-size: 22rpx;
}
.content {
  display: block;
  font-size: 26rpx;
  color: #e6edf3;
  margin-top: 6rpx;
  word-break: break-all;
}
</style>
