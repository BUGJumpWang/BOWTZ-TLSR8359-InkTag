import { MAX_BIN, OTA_SERVICE, OTA_DATA, INKTAG_SERVICE, INKTAG_COMMAND,
  inspectBin, hex, parseIdentity, classifyVerification, sendNativeBin, commitNativeBin } from './protocol.mjs';

const el = Object.fromEntries([...document.querySelectorAll('[id]')].map((node) => [node.id, node]));
const supported = !!(window.isSecureContext && navigator.bluetooth && globalThis.crypto?.subtle);
const sleep = (milliseconds) => new Promise((resolve) => setTimeout(resolve, milliseconds));
let busy = false;
let phase = 'idle';
let device;
let link;
let selected;
let staged;
let target;
let aborter;
let sawDisconnect = false;
let fileGeneration = 0;
let transaction = 0;

function report(message) {
  el.status.textContent = message;
  el.log.textContent = (el.log.textContent + new Date().toLocaleTimeString() + '  ' + message + '\n').slice(-10000);
}

function ready() {
  return !!(selected && el.confirm.checked);
}

function draw() {
  el.connect.disabled = !supported || busy || !!staged || !!target;
  el.start.disabled = busy || !!staged || !!target || !link?.server.connected || !ready();
  el.commit.disabled = busy || !staged || !link?.server.connected;
  el.cancel.disabled = !aborter || phase !== 'sending';
  el.verify.disabled = busy || !target;
  for (const name of ['bin', 'confirm']) el[name].disabled = busy || !!staged || !!target;
}

async function deadline(task, milliseconds, label) {
  let timer;
  try {
    return await Promise.race([Promise.resolve().then(task), new Promise((_, reject) => {
      timer = setTimeout(() => reject(Error(label + '超时。')), milliseconds);
    })]);
  } finally {
    clearTimeout(timer);
  }
}

async function command(characteristic, opcode) {
  transaction = transaction % 255 + 1;
  const id = transaction;
  let handler;
  try {
    const answer = new Promise((resolve, reject) => {
      handler = (event) => {
        const value = event.target.value;
        if (value.byteLength < 3 || value.getUint8(0) !== opcode || value.getUint8(1) !== id) return;
        if (value.getUint8(2)) reject(Error('设备拒绝查询：' + value.getUint8(2)));
        else resolve(new Uint8Array(value.buffer, value.byteOffset + 3, value.byteLength - 3).slice());
      };
      characteristic.addEventListener('characteristicvaluechanged', handler);
    });
    const [, response] = await deadline(() => Promise.all([
      characteristic.writeValueWithResponse(Uint8Array.of(opcode, id, 0x10)), answer,
    ]), 8000, '设备查询');
    return response;
  } finally {
    if (handler) characteristic.removeEventListener('characteristicvaluechanged', handler);
  }
}

async function open(wanted) {
  try {
    const server = await deadline(() => wanted.gatt.connect(), 12000, '连接设备');
    const service = await deadline(() => server.getPrimaryService(INKTAG_SERVICE), 8000, '查找 InkTag 服务');
    const commandCharacteristic = await deadline(() => service.getCharacteristic(INKTAG_COMMAND), 8000, '查找命令通道');
    await deadline(() => commandCharacteristic.startNotifications(), 8000, '订阅命令通道');
    const hello = await command(commandCharacteristic, 1);
    if (hello.length < 6 || hello[0] !== 1 || hello[1] !== 0x10) throw Error('不是受支持的 InkTag App V2。');
    const identity = parseIdentity(await command(commandCharacteristic, 3));
    const otaService = await deadline(() => server.getPrimaryService(OTA_SERVICE), 8000, '查找 OTA 服务');
    const otaCharacteristic = await deadline(() => otaService.getCharacteristic(OTA_DATA), 8000, '查找 OTA 通道');
    if (!otaCharacteristic.properties.writeWithoutResponse || !otaCharacteristic.properties.read)
      throw Error('此设备未提供原生 Telink OTA 所需的特征值。');
    return { server, command: commandCharacteristic, ota: otaCharacteristic, identity };
  } catch (error) {
    wanted.gatt.disconnect();
    throw error;
  }
}

function onDisconnected(event) {
  if (event.target !== device) return;
  if (target && (phase === 'finalizing' || phase === 'verifying')) sawDisconnect = true;
  if (!busy && !target) report('设备已断开。');
  draw();
}

el.connect.addEventListener('click', async () => {
  busy = true;
  draw();
  try {
    const next = await navigator.bluetooth.requestDevice({
      filters: [{ namePrefix: 'IKT_TL_' }],
      optionalServices: [INKTAG_SERVICE, OTA_SERVICE],
    });
    if (device) {
      device.removeEventListener('gattserverdisconnected', onDisconnected);
      device.gatt.disconnect();
    }
    device = next;
    device.addEventListener('gattserverdisconnected', onDisconnected);
    link = await open(device);
    const identity = link.identity;
    el.device.textContent = identity.name + ' · 固件 ' + identity.version + ' · MAC ' + identity.mac.toUpperCase();
    report('已确认 BOWTZ 设备。请选择正式完整 BIN。');
  } catch (error) {
    link = undefined;
    el.device.textContent = '未确认设备。';
    report(error.message);
  } finally {
    busy = false;
    draw();
  }
});

el.bin.addEventListener('change', async () => {
  const ticket = ++fileGeneration;
  const file = el.bin.files[0];
  selected = undefined;
  el.confirm.checked = false;
  draw();
  try {
    if (!file) {
      el.image.textContent = '尚未选择文件。';
      return;
    }
    if (!/\.bin$/i.test(file.name) || file.size > MAX_BIN)
      throw Error('请选择 192 KiB 以内的完整 .bin。');
    const bytes = new Uint8Array(await file.arrayBuffer());
    const info = inspectBin(bytes);
    const sha = hex(new Uint8Array(await crypto.subtle.digest('SHA-256', bytes)));
    if (ticket !== fileGeneration) return;
    selected = { bytes, sha, ...info };
    el.image.textContent = file.name + ' · ' + bytes.length + ' 字节\n启动头、CRC32 和 SHA-256 已自动检查：\n' + sha;
  } catch (error) {
    if (ticket === fileGeneration) el.image.textContent = error.message;
  } finally {
    draw();
  }
});

el.confirm.addEventListener('change', draw);
el.cancel.addEventListener('click', () => aborter?.abort());

async function verify() {
  if (!sawDisconnect) {
    report('尚未看到写入后的设备重启，请等待重启后再核对。');
    return;
  }
  phase = 'verifying';
  const old = target;
  for (let attempt = 0; attempt < 3; ++attempt) {
    try {
      link = await open(device);
      break;
    } catch (error) {
      if (attempt === 2) {
        report('暂未重连，升级结果未知。设备重新广播后再点“重连核对”。');
        return;
      }
      await sleep(1500);
    }
  }
  const after = link.identity;
  const code = classifyVerification(old.before, after, old);
  const messages = {
    verified: '升级确认：同一设备已上线，运行镜像大小和 CRC32 与所选 BIN 一致。固件 ' + after.version,
    'already-matched': '设备已上线且镜像匹配。升级前已是这个 BIN，无法仅凭读回证明本次重写。',
    unverified: '设备已上线，固件 ' + after.version + '；该固件未报告镜像信息，升级结果未确认。',
    'wrong-device': '读回身份不一致，未确认升级。',
    mismatch: '设备已上线，但运行镜像与所选 BIN 不一致，升级未获确认。',
    recovery: '设备还在 Recovery，升级未获确认。',
  };
  report(messages[code]);
  if (code === 'wrong-device') {
    link.server.disconnect();
    link = undefined;
  } else {
    el.device.textContent = after.name + ' · 固件 ' + after.version + ' · MAC ' + after.mac.toUpperCase();
  }
  if (code === 'verified') staged = undefined;
  target = undefined;
  phase = 'idle';
  el.confirm.checked = false;
}

el.verify.addEventListener('click', async () => {
  if (!target || busy) return;
  busy = true;
  draw();
  try {
    await verify();
  } catch (error) {
    report('核对未完成：' + error.message);
  } finally {
    busy = false;
    draw();
  }
});

el.start.addEventListener('click', async () => {
  if (busy || staged || target || !link?.server.connected || !ready()) return;
  busy = true;
  el.progress.value = 0;
  draw();
  const { server, command: commandCharacteristic, ota, identity } = link;
  const image = selected;
  try {
    const status = await command(commandCharacteristic, 4);
    if (status.length < 16 || status[0] !== 1) throw Error('无法确认设备空闲。');
    if (status[2] & 0x11) throw Error('设备正在刷屏或传图，请等它空闲后再开始。');
    phase = 'sending';
    aborter = new AbortController();
    draw();
    report('开始发送完整 BIN 到备用区。屏幕进度保持等待，发送完成后再点红色“写入固件”。');
    const io = {
      connected: () => server.connected,
      write: (data) => deadline(() => ota.writeValueWithoutResponse(data), 5000, '写入 OTA'),
      barrier: () => deadline(() => ota.readValue(), 5000, '等待 BLE 数据送达'),
    };
    let lastPercent = -1;
    const result = await sendNativeBin(io, image.bytes, {
      signal: aborter.signal,
      deferCommit: true,
      onProgress: (sent, total) => {
        const percent = Math.floor(sent * 100 / total);
        if (percent !== lastPercent) {
          lastPercent = percent;
          el.progress.value = percent;
          el.status.textContent = '备用区接收 ' + sent + ' / ' + total + ' 字节（' + percent + '%）；屏幕仍等待提交。';
        }
      },
    });
    staged = { size: image.size, checksum: image.checksum, blocks: result.blocks, before: identity };
    phase = 'staged';
    report('完整 BIN 已发送到备用区。屏幕保持等待；点击红色“写入固件”后才会校验、显示提交进度并重启。');
  } catch (error) {
    if (aborter) {
      server.disconnect();
      link = undefined;
    }
    report('未完成发送：' + error.message + (aborter ? ' 等设备退出旧传输后再重连。' : ''));
  } finally {
    aborter = undefined;
    busy = false;
    if (!staged) phase = 'idle';
    draw();
  }
});

el.commit.addEventListener('click', async () => {
  if (busy || !staged || !link?.server.connected) return;
  busy = true;
  draw();
  const { server, ota } = link;
  const image = staged;
  let submitted = false;
  sawDisconnect = false;
  target = { size: image.size, checksum: image.checksum, before: image.before };
  phase = 'finalizing';
  report('提交写入请求。价签正在复核备用区完整 BIN，屏幕每 20% 更新一次；请勿断电。');
  draw();
  try {
    await commitNativeBin({
      connected: () => server.connected,
      write: (data) => deadline(() => ota.writeValueWithoutResponse(data), 5000, '提交 OTA'),
    }, image.blocks);
    submitted = true;
    for (let attempt = 0; attempt < 60 && !sawDisconnect; ++attempt) await sleep(250);
    if (sawDisconnect) await sleep(900);
    await verify();
  } catch (error) {
    report((submitted ? '固件已提交，等待重连核对：' : '提交结果未知：') + error.message);
  } finally {
    busy = false;
    draw();
  }
});

el.compat.hidden = supported;
if (!supported) el.compat.textContent = '需要 HTTPS（或 localhost）和支持 Web Bluetooth 的桌面 Chrome / Edge。不要双击本地 HTML。';
draw();
