let bleDevice, gattServer;
let epdService, epdChar;
let startTime, msgIndex;
let canvas, ctx, textDecoder;
let paintManager, cropManager;
let rleSupport, debugMode;
let partialRefresh = false; // firmware refreshes the clock without flashing
let guiOptionsSupport = false; // firmware has display language / lunar options
let randomSupport = false; // firmware has the random mode

const EpdCmd = {
  SET_PINS: 0x00,
  INIT: 0x01,
  CLEAR: 0x02,
  SEND_CMD: 0x03,
  SEND_DATA: 0x04,
  REFRESH: 0x05,
  SLEEP: 0x06,

  SET_TIME: 0x20,
  SET_WEEK_START: 0x21,
  SET_GUI: 0x22, // display language + lunar calendar on/off

  WRITE_IMG: 0x30, // v1.6

  SET_CONFIG: 0x90,
  SYS_RESET: 0x91,
  SYS_SLEEP: 0x92,
  CFG_ERASE: 0x99,
};

const canvasSizes = [
  { name: '1.54_152_152', width: 152, height: 152 },
  { name: '1.54_200_200', width: 200, height: 200 },
  { name: '2.13_104_212', width: 104, height: 212 },
  { name: '2.13_122_250', width: 122, height: 250 },
  { name: '2.13_128_250', width: 128, height: 250 },
  { name: '2.66_152_296', width: 152, height: 296 },
  { name: '2.66_184_360', width: 184, height: 360 },
  { name: '2.9_168_384', width: 168, height: 384 },
  { name: '3.5_184_384', width: 184, height: 384 },
  { name: '3.5_360_600', width: 360, height: 600 },
  { name: '3.7_240_416', width: 240, height: 416 },
  { name: '3.7_280_480', width: 280, height: 480 },
  { name: '3.97_800_480', width: 800, height: 480 },
  { name: '3.98_768_552', width: 768, height: 552 },
  { name: '4.2_400_300', width: 400, height: 300 },
  { name: '5.79_792_272', width: 792, height: 272 },
  { name: '5.83_600_448', width: 600, height: 448 },
  { name: '5.83_648_480', width: 648, height: 480 },
  { name: '7.5_640_384', width: 640, height: 384 },
  { name: '7.5_800_480', width: 800, height: 480 },
  { name: '7.5_880_528', width: 880, height: 528 },
  { name: '10.2_960_640', width: 960, height: 640 },
  { name: '10.85_1360_480', width: 1360, height: 480 },
  { name: '11.6_960_640', width: 960, height: 640 },
  { name: '4.0E6_600_400', width: 600, height: 400 },
  { name: '7.3E6_800_480', width: 800, height: 480 },
];

let chain = Promise.resolve();

function enqueue(operation) {
  chain = chain.then(operation).catch((e) => {
    console.error(e);
  });
  return chain;
}

function hex2bytes(hex) {
  for (var bytes = [], c = 0; c < hex.length; c += 2)
    bytes.push(parseInt(hex.substr(c, 2), 16));
  return new Uint8Array(bytes);
}

function bytes2hex(data) {
  return new Uint8Array(data).reduce(
    function (memo, i) {
      return memo + ("0" + i.toString(16)).slice(-2);
    }, "");
}

function intToHex(intIn) {
  let stringOut = ("0000" + intIn.toString(16)).substr(-4)
  return stringOut.substring(2, 4) + stringOut.substring(0, 2);
}

function resetVariables() {
  gattServer = null;
  epdService = null;
  epdChar = null;
  msgIndex = 0;
  rleSupport = false;
  partialRefresh = false;
  guiOptionsSupport = false;
  randomSupport = false;
  document.getElementById("log").value = '';
}

async function write(cmd, data, withResponse = true) {
  if (!epdChar) {
    addLog(t('serviceUnavailable'));
    return false;
  }
  let payload = [cmd];
  if (data) {
    if (typeof data == 'string') data = hex2bytes(data);
    if (data instanceof Uint8Array) data = Array.from(data);
    payload.push(...data)
  }
  return enqueue(async function() {
    if (debugMode) addLog(bytes2hex(payload), '⇑');
    if (withResponse)
      return epdChar.writeValueWithResponse(Uint8Array.from(payload));
    else
      return epdChar.writeValueWithoutResponse(Uint8Array.from(payload));
  });
}

async function writeImage(data, step = 'bw') {
  const chunkSize = document.getElementById('mtusize').value - 2;
  const interleavedCount = document.getElementById('interleavedcount').value;
  let noReplyCount = interleavedCount;
  let totalRleLength = 0;
  const stepText = t(step === 'bw' ? 'chunkBW' : 'chunkRed');

  // Use RLE only when its complete encoded stream is smaller than the
  // original data. Each RLE chunk contains complete codes.
  const rleChunks = rleSupport ? rleCompressMTU(data, chunkSize) : null;
  const rleLength = rleChunks ? rleChunks.reduce((total, chunk) => total + chunk.length, 0) : data.length;
  const useRle = rleSupport && rleLength < data.length;
  const totalChunks = useRle ? rleChunks.length : Math.ceil(data.length / chunkSize);

  for (let i = 0; i < totalChunks; i++) {
    let chunk;
    if (useRle) {
      chunk = rleChunks[i];
      totalRleLength += chunk.length;
    } else {
      const off = i * chunkSize;
      chunk = data.slice(off, off + chunkSize);
    }

    const currentTime = (new Date().getTime() - startTime) / 1000.0;
    setStatus(t('chunkProgress', { step: stepText, i: i + 1, total: totalChunks, time: currentTime }));

    const payload = [
      rleSupport
        ?
        (step === 'bw' ? 0x00 : 0x01) | (i === 0 ? 0x02 : 0x00) | (useRle ? 0x04 : 0x00)
        :
        (step === 'bw' ? 0x0F : 0x00) | (i === 0 ? 0x00 : 0xF0)
      ,
      ...chunk,
    ];
    if (noReplyCount > 0) {
      await write(EpdCmd.WRITE_IMG, payload, false);
      noReplyCount--;
    } else {
      await write(EpdCmd.WRITE_IMG, payload, true);
      noReplyCount = interleavedCount;
    }
  }
}

async function setDriver() {
  await write(EpdCmd.SET_PINS, document.getElementById("epdpins").value);
  await write(EpdCmd.INIT, document.getElementById("epddriver").value);
}

async function syncTime(mode) {
  if (mode === 2 && !partialRefresh) {
    if (!confirm(t('clockWarning'))) return;
  }
  const timestamp = new Date().getTime() / 1000;
  const data = new Uint8Array([
    (timestamp >> 24) & 0xFF,
    (timestamp >> 16) & 0xFF,
    (timestamp >> 8) & 0xFF,
    timestamp & 0xFF,
    -(new Date().getTimezoneOffset() / 60),
    mode
  ]);
  await write(EpdCmd.SET_TIME, data);
  addLog(t('timeSynced'));
  addLog(t('waitRefresh'));
}

async function setGuiOptions() {
  const lang = parseInt(document.getElementById('guiLang').value);
  const lunar = document.getElementById('guiLunar').checked ? 1 : 0;
  const flip = document.getElementById('guiFlip').checked ? 1 : 0;
  await write(EpdCmd.SET_GUI, [lang, lunar, flip]);
  addLog(t('waitRefresh'));
}

async function setWeekStart() {
  await write(EpdCmd.SET_WEEK_START, [parseInt(document.getElementById('weekStart').value)]);
  addLog(t('waitRefresh'));
}

async function clearScreen() {
  if (confirm(t('confirmClearScreen'))) {
    await write(EpdCmd.CLEAR);
    addLog(t('clearSent'));
    addLog(t('waitRefresh'));
  }
}

async function sendcmd() {
  const cmdTXT = document.getElementById('cmdTXT').value;
  if (cmdTXT == '') return;
  const bytes = hex2bytes(cmdTXT);
  await write(bytes[0], bytes.length > 1 ? bytes.slice(1) : null);
}

function convertUC8159(blackWhiteData, redWhiteData) {
  const halfLength = blackWhiteData.length;
  let payloadData = new Uint8Array(halfLength * 4);
  let payloadIdx = 0;
  let black_data, color_data, data;
  for (let i = 0; i < halfLength; i++) {
    black_data = blackWhiteData[i];
    color_data = redWhiteData[i];
    for (let j = 0; j < 8; j++) {
      if ((color_data & 0x80) == 0x00) data = 0x04;  // red
      else if ((black_data & 0x80) == 0x00) data = 0x00;  // black
      else data = 0x03;  // white
      data = (data << 4) & 0xFF;
      black_data = (black_data << 1) & 0xFF;
      color_data = (color_data << 1) & 0xFF;
      j++;
      if ((color_data & 0x80) == 0x00) data |= 0x04;  // red
      else if ((black_data & 0x80) == 0x00) data |= 0x00;  // black
      else data |= 0x03;  // white
      black_data = (black_data << 1) & 0xFF;
      color_data = (color_data << 1) & 0xFF;
      payloadData[payloadIdx++] = data;
    }
  }
  return payloadData;
}

async function sendimg() {
  if (cropManager.isCropMode()) {
    alert(t('finishCropSend'));
    return;
  }

  const canvasSize = document.getElementById('canvasSize').value;
  const ditherMode = document.getElementById('ditherMode').value;
  const epdDriverSelect = document.getElementById('epddriver');
  const selectedOption = epdDriverSelect.options[epdDriverSelect.selectedIndex];

  if (selectedOption.getAttribute('data-size') !== canvasSize) {
    if (!confirm(t('sizeMismatch'))) return;
  }
  if (selectedOption.getAttribute('data-color') !== ditherMode) {
    if (!confirm(t('colorMismatch'))) return;
  }

  startTime = new Date().getTime();
  const status = document.getElementById("status");
  status.parentElement.style.display = "block";

  const imageData = ctx.getImageData(0, 0, canvas.width, canvas.height);
  const processedData = processImageData(imageData, ditherMode);

  updateButtonStatus(true);

  await write(EpdCmd.INIT);

  if (ditherMode === 'threeColor') {
    const halfLength = Math.floor(processedData.length / 2);
    const blackWhiteData = processedData.slice(0, halfLength);
    const redWhiteData = processedData.slice(halfLength);
    if (['08', '09', '0e', '0f'].includes(epdDriverSelect.value)) {
      await writeImage(convertUC8159(blackWhiteData, redWhiteData), 'bw');
    } else {
      await writeImage(blackWhiteData, 'bw');
      await writeImage(redWhiteData, 'red');
    }
  } else if (ditherMode === 'blackWhiteColor') {
    if (['08', '09', '0e', '0f'].includes(epdDriverSelect.value)) {
      const emptyData = new Uint8Array(processedData.length).fill(0xFF);
      await writeImage(convertUC8159(processedData, emptyData), 'bw');
    } else {
      await writeImage(processedData, 'bw');
    }
  } else if (ditherMode === 'fourColor' || ditherMode === 'sixColor') {
    await writeImage(processedData, 'bw');
  } else {
    addLog(t('colorUnsupported'));
    updateButtonStatus();
    return;
  }

  await write(EpdCmd.REFRESH);
  updateButtonStatus();

  const sendTime = (new Date().getTime() - startTime) / 1000.0;
  addLog(t('sendDone', { time: sendTime }));
  setStatus(t('sendDone', { time: sendTime }));
  addLog(t('waitRefresh'));
  setTimeout(() => {
    status.parentElement.style.display = "none";
  }, 5000);
}

function downloadDataArray() {
  if (cropManager.isCropMode()) {
    alert(t('finishCropDownload'));
    return;
  }

  const mode = document.getElementById('ditherMode').value;
  const imageData = ctx.getImageData(0, 0, canvas.width, canvas.height);
  const processedData = processImageData(imageData, mode);

  if (mode === 'sixColor' && processedData.length !== canvas.width * canvas.height) {
    console.log(`expected ${canvas.width * canvas.height} bytes, got ${processedData.length}`);
    addLog(t('arrayMismatch'));
    return;
  }

  const dataLines = [];
  for (let i = 0; i < processedData.length; i++) {
    const hexValue = (processedData[i] & 0xff).toString(16).padStart(2, '0');
    dataLines.push(`0x${hexValue}`);
  }

  const formattedData = [];
  for (let i = 0; i < dataLines.length; i += 16) {
    formattedData.push(dataLines.slice(i, i + 16).join(', '));
  }

  const colorModeValue = mode === 'sixColor' ? 0 : mode === 'fourColor' ? 1 : mode === 'blackWhiteColor' ? 2 : 3;
  const arrayContent = [
    'const uint8_t imageData[] PROGMEM = {',
    formattedData.join(',\n'),
    '};',
    `const uint16_t imageWidth = ${canvas.width};`,
    `const uint16_t imageHeight = ${canvas.height};`,
    `const uint8_t colorMode = ${colorModeValue};`
  ].join('\n');

  const blob = new Blob([arrayContent], { type: 'text/plain' });
  const link = document.createElement('a');
  link.download = 'imagedata.h';
  link.href = URL.createObjectURL(blob);
  link.click();
  URL.revokeObjectURL(link.href);
}

function updateButtonStatus(forceDisabled = false) {
  const connected = gattServer != null && gattServer.connected;
  const status = forceDisabled ? 'disabled' : (connected ? null : 'disabled');
  document.getElementById("reconnectbutton").disabled = (gattServer == null || gattServer.connected) ? 'disabled' : null;
  document.getElementById("sendcmdbutton").disabled = status;
  document.getElementById("calendarmodebutton").disabled = status;
  document.getElementById("clockmodebutton").disabled = status;
  document.getElementById("randommodebutton").disabled = randomSupport ? status : 'disabled';
  document.getElementById("clearscreenbutton").disabled = status;
  document.getElementById("sendimgbutton").disabled = status;
  document.getElementById("setDriverbutton").disabled = status;
  const guiStatus = guiOptionsSupport ? status : 'disabled';
  document.getElementById("weekStart").disabled = status;
  document.getElementById("guiLang").disabled = guiStatus;
  document.getElementById("guiLunar").disabled = guiStatus;
  document.getElementById("guiFlip").disabled = guiStatus;
}

function disconnect() {
  updateButtonStatus();
  resetVariables();
  addLog(t('disconnected'));
  setConnectLabel(false);
}

async function preConnect() {
  if (gattServer != null && gattServer.connected) {
    if (bleDevice != null && bleDevice.gatt.connected) {
      bleDevice.gatt.disconnect();
    }
  }
  else {
    resetVariables();
    try {
      bleDevice = await navigator.bluetooth.requestDevice({
        filters: [
          { services: ['62750001-d828-918d-fb46-b6c11c675aec'] }
        ],
      });
    } catch (e) {
      console.error(e);
      if (e.message) addLog("requestDevice: " + e.message);
      addLog(t('checkBluetooth'));
      addLog(t('browserDesktop'));
      addLog(t('browserAndroid'));
      addLog(t('browserIOS'));
      return;
    }

    await bleDevice.addEventListener('gattserverdisconnected', disconnect);
    setTimeout(async function () { await connect(); }, 300);
  }
}

async function reConnect() {
  if (bleDevice != null && bleDevice.gatt.connected)
    bleDevice.gatt.disconnect();
  resetVariables();
  addLog(t('reconnecting'));
  setTimeout(async function () { await connect(); }, 300);
}

function handleNotify(value, idx) {
  const data = new Uint8Array(value.buffer, value.byteOffset, value.byteLength);
  if (idx == 0) {
    if (debugMode) addLog(t('configReceived', { hex: bytes2hex(data) }));
    const epdpins = document.getElementById("epdpins");
    const epddriver = document.getElementById("epddriver");
    epdpins.value = bytes2hex(data.slice(0, 7));
    if (data.length > 10) epdpins.value += bytes2hex(data.slice(10, 11));
    epddriver.value = bytes2hex(data.slice(7, 8));
    if (data.length > 12) document.getElementById('weekStart').value = data[12] === 1 ? '1' : '0';
    if (data.length > 14) {
      // Unset bytes read as 0xFF: Vietnamese with the lunar calendar shown.
      document.getElementById('guiLang').value = data[13] <= 2 ? String(data[13]) : '0';
      document.getElementById('guiLunar').checked = data[14] !== 0;
      document.getElementById('guiFlip').checked = data.length > 15 && data[15] === 1;
    }
    updateDitcherOptions();
  } else {
    const msg = textDecoder.decode(data);
    if (debugMode) addLog(msg, '⇓');
    if (msg.startsWith('mtu=') && msg.length > 4) {
      const mtuSize = parseInt(msg.substring(4));
      document.getElementById('mtusize').value = mtuSize;
      if (debugMode) addLog(t('mtuUpdated', { mtu: mtuSize }));
      if (msg.includes('rle=1')) {
        rleSupport = true;
        if (debugMode) addLog(t('rleEnabled'));
      }
    } else if (msg.startsWith('gui=')) {
      guiOptionsSupport = msg.includes('gui=1');
      randomSupport = msg.includes('r=1');
      partialRefresh = msg.includes('pr=1');
      // languages of this firmware build, bit 0 Vietnamese, 1 English, 2 Chinese
      const l = msg.match(/ l=(\d+)/);
      const langs = l ? parseInt(l[1]) : 7;
      for (const opt of document.querySelectorAll('#guiLang option'))
        opt.disabled = !(langs & (1 << parseInt(opt.value)));
      updateButtonStatus();
    } else if (debugMode && msg.startsWith('t=') && msg.length > 2) {
      const ts = parseInt(msg.substring(2)) + new Date().getTimezoneOffset() * 60;
      addLog(t('remoteTime', { time: new Date(ts * 1000).toLocaleString() }));
      addLog(t('localTime', { time: new Date().toLocaleString() }));
    }
  }
}

async function connect() {
  if (bleDevice == null || epdChar != null) return;

  try {
    addLog(t('connecting', { name: bleDevice.name }));
    gattServer = await bleDevice.gatt.connect();
    epdService = await gattServer.getPrimaryService('62750001-d828-918d-fb46-b6c11c675aec');
    epdChar = await epdService.getCharacteristic('62750002-d828-918d-fb46-b6c11c675aec');
  } catch (e) {
    console.error(e);
    if (e.message) addLog("connect: " + e.message);
    disconnect();
    return;
  }

  try {
    const versionChar = await epdService.getCharacteristic('62750003-d828-918d-fb46-b6c11c675aec');
    const versionData = await versionChar.readValue();
    const data = new Uint8Array(versionData.buffer, versionData.byteOffset, versionData.byteLength);
    if (data.length > 1)
      addLog(t('fwVersion', { ver: textDecoder.decode(data) }));
    else if (data.length === 1)
      addLog(t('fwVersion', { ver: `${data[0] >> 4}.${data[0] & 0x0f}` }));
    else
      addLog(t('fwVersionUnknown'));
  } catch (e) {
    console.error(e);
    const oldURL = "https://tsl0922.github.io/EPD-nRF5/v1.5";
    alert(t('fwTooOld'));
    if (confirm(t('openOldTool'))) location.href = oldURL;
    setTimeout(() => {
      addLog(t('oldToolHint', { url: oldURL }));
    }, 500);
  }

  try {
    await epdChar.startNotifications();
    epdChar.addEventListener('characteristicvaluechanged', (event) => {
      handleNotify(event.target.value, msgIndex++);
    });
  } catch (e) {
    console.error(e);
    if (e.message) addLog("startNotifications: " + e.message);
  }

  await write(EpdCmd.INIT);

  setConnectLabel(true);
  updateButtonStatus();
}

// Point the firmware links at the files of the newest release (pre-releases included, so the
// GitHub "latest" shortcut cannot be used). Without network the links lead to the releases page.
async function loadFirmwareLinks() {
  try {
    const res = await fetch('https://api.github.com/repos/ptrinh/nRF5-ePaper/releases?per_page=5');
    if (!res.ok) return;
    const release = (await res.json()).find((r) => !r.draft && r.assets.some((a) => a.name.startsWith('epd-2.13-')));
    if (!release) return;
    for (const link of document.querySelectorAll('[data-fw]')) {
      const asset = release.assets.find((a) => a.name === link.dataset.fw);
      if (asset) {
        link.href = asset.browser_download_url;
        link.setAttribute('download', '');
      }
    }
    const el = document.getElementById('fw-version');
    el.dataset.tag = release.tag_name;
    el.dataset.date = release.published_at.slice(0, 10);
    showFirmwareVersion();
  } catch (e) {
    console.error(e);
  }
}

function showFirmwareVersion() {
  const el = document.getElementById('fw-version');
  if (el.dataset.tag) el.textContent = t('fwLatest', { tag: el.dataset.tag, date: el.dataset.date });
}

function setConnectLabel(connected) {
  const button = document.getElementById("connectbutton");
  button.dataset.i18n = connected ? 'disconnect' : 'connect';
  button.textContent = t(button.dataset.i18n);
}

function setStatus(statusText) {
  document.getElementById("status").innerHTML = statusText;
}

function addLog(logTXT, action = '') {
  const log = document.getElementById("log");
  const now = new Date();
  const time = String(now.getHours()).padStart(2, '0') + ":" +
    String(now.getMinutes()).padStart(2, '0') + ":" +
    String(now.getSeconds()).padStart(2, '0') + " ";

  const logEntry = document.createElement('div');
  const timeSpan = document.createElement('span');
  logEntry.className = 'log-line';
  timeSpan.className = 'time';
  timeSpan.textContent = time;
  logEntry.appendChild(timeSpan);

  if (action !== '') {
    const actionSpan = document.createElement('span');
    actionSpan.className = 'action';
    actionSpan.innerHTML = action;
    logEntry.appendChild(actionSpan);
  }
  logEntry.appendChild(document.createTextNode(logTXT));

  log.appendChild(logEntry);
  log.scrollTop = log.scrollHeight;

  while (log.childNodes.length > 20) {
    log.removeChild(log.firstChild);
  }
}

function clearLog() {
  document.getElementById("log").innerHTML = '';
}

function fillCanvas(style) {
  ctx.fillStyle = style;
  ctx.fillRect(0, 0, canvas.width, canvas.height);
}

function setCanvasTitle(title) {
  const canvasTitle = document.querySelector('.canvas-title');
  if (canvasTitle) {
    canvasTitle.innerText = title;
    canvasTitle.style.display = title && title !== '' ? 'block' : 'none';
  }
}

function updateImage() {
  const imageFile = document.getElementById('imageFile');
  if (imageFile.files.length == 0) {
    fillCanvas('white');
    return;
  }

  const image = new Image();
  image.onload = function () {
    URL.revokeObjectURL(this.src);
    if (image.width / image.height == canvas.width / canvas.height) {
      if (cropManager.isCropMode()) cropManager.exitCropMode();
      ctx.drawImage(image, 0, 0, image.width, image.height, 0, 0, canvas.width, canvas.height);
      convertDithering();
    } else {
      alert(t('cropPrompt'));
      paintManager.setActiveTool(null, '');
      cropManager.initializeCrop();
    }
  };
  image.src = URL.createObjectURL(imageFile.files[0]);
}

function updateCanvasSize() {
  const selectedSizeName = document.getElementById('canvasSize').value;
  const selectedSize = canvasSizes.find(size => size.name === selectedSizeName);

  canvas.width = selectedSize.width;
  canvas.height = selectedSize.height;

  updateImage();
}

function updateDitcherOptions() {
  const epdDriverSelect = document.getElementById('epddriver');
  const selectedOption = epdDriverSelect.options[epdDriverSelect.selectedIndex];
  const colorMode = selectedOption.getAttribute('data-color');
  const canvasSize = selectedOption.getAttribute('data-size');

  if (colorMode) document.getElementById('ditherMode').value = colorMode;
  if (canvasSize) document.getElementById('canvasSize').value = canvasSize;

  updateCanvasSize(); // always update image
}

function rotateCanvas() {
  const currentWidth = canvas.width;
  const currentHeight = canvas.height;

  // Capture current canvas content
  const imageData = ctx.getImageData(0, 0, currentWidth, currentHeight);

  // Swap canvas dimensions
  canvas.width = currentHeight;
  canvas.height = currentWidth;

  // Create temporary canvas for rotation
  const tempCanvas = document.createElement('canvas');
  tempCanvas.width = currentWidth;
  tempCanvas.height = currentHeight;
  const tempCtx = tempCanvas.getContext('2d');
  tempCtx.putImageData(imageData, 0, 0);

  // Draw rotated image on the resized canvas
  ctx.translate(canvas.width / 2, canvas.height / 2);
  ctx.rotate(90 * Math.PI / 180);
  ctx.drawImage(tempCanvas, -currentWidth / 2, -currentHeight / 2);
  ctx.setTransform(1, 0, 0, 1, 0, 0); // Reset transform

  paintManager.clearHistory(); // Clear history as canvas size changed
  paintManager.clearElements(); // Clear stored text positions and line segments
  paintManager.saveToHistory(); // Save rotated canvas to history
}

function clearCanvas() {
  if (confirm(t('confirmClearCanvas'))) {
    fillCanvas('white');
    paintManager.clearElements(); // Clear stored text positions and line segments
    if (cropManager.isCropMode()) cropManager.exitCropMode();
    paintManager.saveToHistory(); // Save cleared canvas to history
    return true;
  }
  return false;
}

function convertDithering() {
  paintManager.redrawTextElements();
  paintManager.redrawLineSegments();

  const contrast = parseFloat(document.getElementById('ditherContrast').value);
  const currentImageData = ctx.getImageData(0, 0, canvas.width, canvas.height);
  const imageData = new ImageData(
    new Uint8ClampedArray(currentImageData.data),
    currentImageData.width,
    currentImageData.height
  );

  adjustContrast(imageData, contrast);

  const alg = document.getElementById('ditherAlg').value;
  const strength = parseFloat(document.getElementById('ditherStrength').value);
  const mode = document.getElementById('ditherMode').value;
  const processedData = processImageData(ditherImage(imageData, alg, strength, mode), mode);
  const finalImageData = decodeProcessedData(processedData, canvas.width, canvas.height, mode);
  ctx.putImageData(finalImageData, 0, 0);

  paintManager.saveToHistory(); // Save dithered image to history
}

function applyDither() {
  cropManager.finishCrop(() => convertDithering());
}

function initEventHandlers() {
  document.getElementById("ditherStrength").addEventListener("input", (e) => {
    document.getElementById("ditherStrengthValue").innerText = parseFloat(e.target.value).toFixed(1);
    applyDither();
  });
  document.getElementById("ditherContrast").addEventListener("input", (e) => {
    document.getElementById("ditherContrastValue").innerText = parseFloat(e.target.value).toFixed(1);
    applyDither();
  });
}

function checkDebugMode() {
  const link = document.getElementById('debug-toggle');
  const urlParams = new URLSearchParams(window.location.search);
  debugMode = urlParams.get('debug') === 'true';

  if (debugMode) {
    document.body.classList.add('dark-mode');
    link.dataset.i18n = 'normalMode';
    link.textContent = t('normalMode');
    link.setAttribute('href', window.location.pathname);
    addLog(t('devModeWarning'));
  } else {
    document.body.classList.remove('dark-mode');
    link.dataset.i18n = 'devMode';
    link.textContent = t('devMode');
    link.setAttribute('href', window.location.pathname + '?debug=true');
  }
}

document.body.onload = () => {
  initI18n();
  loadFirmwareLinks();
  textDecoder = new TextDecoder();
  canvas = document.getElementById('canvas');
  ctx = canvas.getContext("2d");

  ctx.fillStyle = 'white';
  ctx.fillRect(0, 0, canvas.width, canvas.height);

  paintManager = new PaintManager(canvas, ctx);
  cropManager = new CropManager(canvas, ctx, paintManager);

  paintManager.initPaintTools();
  cropManager.initCropTools();
  initEventHandlers();
  updateButtonStatus();
  checkDebugMode();
}