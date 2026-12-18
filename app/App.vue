<script>
export default {
  onLaunch() {
    console.log('remote-nfc-io app launch')
  }
}
</script>

<style>
page {
  background: #0e1116;
  color: #e6edf3;
  font-size: 15px;
  font-family: -apple-system, 'PingFang SC', 'Microsoft YaHei', sans-serif;
}

.page {
  padding: 18rpx 24rpx 60rpx;
}

.card {
  background: #161b22;
  border: 1rpx solid #232b36;
  border-radius: 24rpx;
  padding: 26rpx;
  margin-bottom: 20rpx;
}

.row {
  display: flex;
  align-items: flex-start;
  padding: 10rpx 0;
}

.label {
  width: 110rpx;
  color: #8b949e;
  font-size: 26rpx;
  flex-shrink: 0;
}

.value {
  flex: 1;
  font-size: 27rpx;
  word-break: break-all;
}

.value.ok {
  color: #3fb950;
}

.mono {
  font-family: Menlo, Consolas, monospace;
  font-size: 25rpx;
}

.primary {
  background: #2f81f7;
  color: #fff;
  border-radius: 18rpx;
  font-size: 32rpx;
  font-weight: 600;
  padding: 26rpx 0;
  margin: 8rpx 0 12rpx;
}

.primary[disabled] {
  background: #21262d;
  color: #6e7681;
}

.ghost {
  background: #21262d;
  color: #e6edf3;
  border-radius: 14rpx;
  font-size: 26rpx;
  margin-right: 14rpx;
}

.hint {
  display: block;
  color: #6e7681;
  font-size: 24rpx;
  line-height: 1.6;
  margin-bottom: 22rpx;
}
</style>
