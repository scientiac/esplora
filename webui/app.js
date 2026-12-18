// MeshCluster — Step-by-step ESP32 configurator, PlatformIO flasher & WebSerial monitor.

const OUTPUT_PINS = [
  { pin: 2, label: 'GPIO 2 (Built-in Blue LED)' },
  { pin: 4, label: 'GPIO 4' },
  { pin: 5, label: 'GPIO 5 (SPI CS)' },
  { pin: 13, label: 'GPIO 13' },
  { pin: 14, label: 'GPIO 14' },
  { pin: 15, label: 'GPIO 15' },
  { pin: 16, label: 'GPIO 16' },
  { pin: 17, label: 'GPIO 17' },
  { pin: 18, label: 'GPIO 18 (SPI SCK)' },
  { pin: 19, label: 'GPIO 19 (SPI MISO)' },
  { pin: 21, label: 'GPIO 21 (I2C SDA)' },
  { pin: 22, label: 'GPIO 22 (I2C SCL)' },
  { pin: 23, label: 'GPIO 23 (SPI MOSI)' },
  { pin: 25, label: 'GPIO 25 (DAC1)' },
  { pin: 26, label: 'GPIO 26 (DAC2)' },
  { pin: 27, label: 'GPIO 27' },
  { pin: 32, label: 'GPIO 32 (ADC1)' },
  { pin: 33, label: 'GPIO 33 (ADC1)' },
];

const INPUT_ONLY_PINS = [
  { pin: 34, label: 'GPIO 34 (Input / ADC1)' },
  { pin: 35, label: 'GPIO 35 (Input / ADC1)' },
  { pin: 36, label: 'GPIO 36 (VP · Input / ADC1)' },
  { pin: 39, label: 'GPIO 39 (VN · Input / ADC1)' },
];

const INPUT_PINS = [...OUTPUT_PINS, ...INPUT_ONLY_PINS];

const SENSOR_META = {
  dht11_temp: { label: 'DHT11 Temperature (°C)', pins: 'dht', unit: 'C', wiring: 'VCC → 3.3V, GND → GND, DATA → chosen GPIO pin.' },
  dht11_hum: { label: 'DHT11 Humidity (%)', pins: 'dht', unit: '%', wiring: 'Uses the same GPIO pin as DHT11 Temperature.' },
  dht22_temp: { label: 'DHT22 Temperature (°C)', pins: 'dht', unit: 'C', wiring: 'VCC → 3.3V, GND → GND, DATA → chosen GPIO pin.' },
  dht22_hum: { label: 'DHT22 Humidity (%)', pins: 'dht', unit: '%', wiring: 'Uses the same GPIO pin as DHT22 Temperature.' },
  bmp280_temp: { label: 'BMP280 Temperature (°C · I2C)', pins: 'i2c', unit: 'C', wiring: 'VCC → 3.3V, GND → GND, SDA → GPIO 21, SCL → GPIO 22.' },
  bmp280_press: { label: 'BMP280 Air Pressure (hPa · I2C)', pins: 'i2c', unit: 'hPa', wiring: 'Shares the same I2C SDA/SCL pins.' },
  bme280_hum: { label: 'BME280 Humidity (% · I2C)', pins: 'i2c', unit: '%', wiring: 'Shares the same I2C SDA/SCL pins.' },
  ultrasonic_cm: { label: 'HC-SR04 Distance (cm)', pins: 'ultra', unit: 'cm', wiring: 'Trig → Output GPIO, Echo → Input GPIO.' },
  digital: { label: 'Button / Door / Motion Sensor', pins: 'in', unit: '', wiring: 'Connect switch between chosen GPIO and GND.' },
  analog_pct: { label: 'Soil / Light / Knob (0–100%)', pins: 'in', unit: '%', wiring: 'Use an ADC1 pin (GPIO 32–39) for best accuracy.' },
  analog_raw: { label: 'Raw Analog Pin (0–4095)', pins: 'in', unit: '', wiring: 'Use an ADC1 pin (GPIO 32–39).' },
};

const TRASH_SVG = '<svg class="ic" viewBox="0 0 24 24"><path d="M3 6h18"/><path d="M8 6V4h8v2"/><path d="M19 6v14a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V6"/></svg>';

function makeDefaultConfig(preset = 'led_switch') {
  const base = {
    node_id: 'gateway',
    cluster_id: 'home',
    role: 'gateway',
    wifi_channel: 6,
    ap_ssid: 'MeshCluster',
    ap_password: '',
    status_led_pin: -1,
    status_led_active_low: false,
    sensors: [],
    controls: [],
    lora: {
      enabled: false,
      chip: 'sx1278',
      freq_mhz: 433.0,
      bandwidth_khz: 125.0,
      sf: 9,
      cr: 7,
      tx_power: 17,
      sck: 18,
      miso: 19,
      mosi: 23,
      ss: 5,
      dio0: 26,
      rst: 14,
      busy: -1,
    },
  };

  if (preset === 'led_switch') {
    base.controls.push({
      key: 'led',
      mode: 'binary',
      pin: 2,
      active_low: false,
      safe_boot: 0,
      post_timer: 0,
      pwm_channel: 0,
      pwm_freq_hz: 5000,
      min_duty: 0,
      max_duty: 255,
      max_duration_ms: 86400000,
    });
  } else if (preset === 'edge_sensor') {
    base.role = 'edge';
    base.node_id = 'sensor_1';
    base.status_led_pin = 2;
    base.sensors.push(
      { key: 'temp', kind: 'dht11_temp', pin: 4, pin2: -1, param: 0, pullup: false, deadband: 0.5, poll_ms: 3000, scale: 1, offset: 0, unit: 'C' },
      { key: 'hum', kind: 'dht11_hum', pin: 4, pin2: -1, param: 0, pullup: false, deadband: 1.0, poll_ms: 3000, scale: 1, offset: 0, unit: '%' },
    );
  } else if (preset === 'edge_switch') {
    base.role = 'edge';
    base.node_id = 'switch_1';
    base.status_led_pin = 2;
    base.controls.push({
      key: 'relay',
      mode: 'binary',
      pin: 16,
      active_low: false,
      safe_boot: 0,
      post_timer: 0,
      pwm_channel: 0,
      pwm_freq_hz: 5000,
      min_duty: 0,
      max_duty: 255,
      max_duration_ms: 86400000,
    });
  }
  return base;
}

let cfg = makeDefaultConfig('led_switch');
let currentStep = 1;
let activePreset = 'led_switch';
let systemPorts = [];
let pioAvailable = false;
let selectedPort = '';
let webSerialPort = null;
let monReader = null;
let monWriter = null;
let monReading = false;
let monLineBuf = '';

const $ = (id) => document.getElementById(id);
const esc = (s) => String(s).replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
const sanitizeKey = (s) => String(s || '').trim().replace(/\s+/g, '_').slice(0, 15);

const toast = (msg) => {
  const t = $('toast');
  t.textContent = msg;
  t.style.display = 'block';
  clearTimeout(t._tid);
  t._tid = setTimeout(() => { t.style.display = 'none'; }, 3000);
};

function goToStep(step) {
  currentStep = step;
  for (let i = 1; i <= 4; i++) {
    $(`step-${i}`).classList.toggle('hidden', i !== step);
    const pill = document.querySelector(`.step-pill[data-step="${i}"]`);
    pill.classList.toggle('active', i === step);
    pill.classList.toggle('done', i < step);
  }
  if (step === 4) renderReview();
  window.scrollTo({ top: 0, behavior: 'smooth' });
}

function populatePinSelect(sel, pins, allowDisabled = false) {
  sel.innerHTML = '';
  if (allowDisabled) {
    const o = document.createElement('option');
    o.value = '-1';
    o.textContent = 'Disabled (-1)';
    sel.appendChild(o);
  }
  pins.forEach((p) => {
    const o = document.createElement('option');
    o.value = String(p.pin);
    o.textContent = p.label;
    sel.appendChild(o);
  });
}

function uniqueKey(prefix) {
  const used = new Set([...cfg.sensors.map((s) => s.key), ...cfg.controls.map((c) => c.key)]);
  if (!used.has(prefix)) return prefix;
  for (let i = 2; i < 99; i++) {
    const k = `${prefix}_${i}`.slice(0, 15);
    if (!used.has(k)) return k;
  }
  return prefix.slice(0, 15);
}

function freeOutputPin(preferPin = null) {
  const used = new Set([
    cfg.status_led_pin,
    ...cfg.controls.map((c) => c.pin),
    ...cfg.sensors.map((s) => s.pin),
    ...cfg.sensors.map((s) => s.pin2),
  ]);
  if (preferPin !== null && !used.has(preferPin)) return preferPin;
  const found = OUTPUT_PINS.find((p) => !used.has(p.pin) && p.pin !== 2) || OUTPUT_PINS.find((p) => !used.has(p.pin));
  return found ? found.pin : 4;
}

function releaseGpio2StatusIfNeeded(pin, label) {
  if (pin === 2 && cfg.status_led_pin === 2) {
    cfg.status_led_pin = -1;
    $('cfg-status-led').value = '-1';
    renderLedModeUi();
    toast(`Switched GPIO 2 to "${label}" (Status Blink disabled).`);
  }
}

function getLedMode() {
  if (cfg.status_led_pin === 2) return 'status';
  if (cfg.controls.some((c) => c.pin === 2)) return 'control';
  return 'off';
}

function renderLedModeUi() {
  const mode = getLedMode();
  $('led-mode-group').querySelectorAll('.seg-btn').forEach((b) => {
    b.classList.toggle('active', b.dataset.ledMode === mode);
  });
  const help = $('led-mode-help');
  if (mode === 'status') {
    help.innerHTML = 'Built-in blue LED (GPIO 2) will <strong>blink automatically</strong> to show connection health.';
  } else if (mode === 'control') {
    help.innerHTML = 'Built-in blue LED (GPIO 2) is added as a <strong>Switch</strong> in Step 3.';
  } else {
    help.innerHTML = 'Built-in blue LED status blinking is <strong>off</strong> (GPIO 2 stays free).';
  }
}

function setLedMode(mode) {
  if (mode === 'status') {
    const idxPin2 = cfg.controls.findIndex((c) => c.pin === 2);
    if (idxPin2 >= 0) {
      if (cfg.controls[idxPin2].key === 'led') {
        cfg.controls.splice(idxPin2, 1);
        renderControls();
      } else {
        toast(`GPIO 2 is used by "${cfg.controls[idxPin2].key}". Move or remove it in Step 3 first.`);
        return;
      }
    }
    if (cfg.sensors.some((s) => s.pin === 2 || s.pin2 === 2)) {
      toast('GPIO 2 is used by a sensor in Step 3.');
      return;
    }
    cfg.status_led_pin = 2;
    $('cfg-status-led').value = '2';
  } else if (mode === 'control') {
    cfg.status_led_pin = -1;
    $('cfg-status-led').value = '-1';
    if (!cfg.controls.some((c) => c.pin === 2)) {
      if (cfg.controls.length >= 8) {
        toast('Maximum 8 controls per board.');
        return;
      }
      cfg.controls.unshift({
        key: uniqueKey('led'),
        mode: 'binary',
        pin: 2,
        active_low: false,
        safe_boot: 0,
        post_timer: 0,
        pwm_channel: 0,
        pwm_freq_hz: 5000,
        min_duty: 0,
        max_duty: 255,
        max_duration_ms: 86400000,
      });
      renderControls();
    }
  } else {
    cfg.status_led_pin = -1;
    $('cfg-status-led').value = '-1';
  }
  renderLedModeUi();
}

function syncFormFromConfig() {
  $('cfg-node-id').value = cfg.node_id || '';
  $('cfg-cluster-id').value = cfg.cluster_id || '';
  $('cfg-wifi-ch').value = String(cfg.wifi_channel || 6);
  $('cfg-ap-ssid').value = cfg.ap_ssid || 'MeshCluster';
  $('cfg-ap-pass').value = cfg.ap_password || '';
  $('cfg-status-led').value = String(cfg.status_led_pin ?? -1);

  $('lora-chip').value = cfg.lora.chip || 'sx1278';
  $('lora-freq').value = String(cfg.lora.freq_mhz ?? 433.0);
  $('lora-sf').value = String(cfg.lora.sf ?? 9);
  $('lora-txp').value = String(cfg.lora.tx_power ?? 17);
  ['sck', 'miso', 'mosi', 'ss', 'dio0', 'rst', 'busy'].forEach((k) => {
    $(`lora-${k}`).value = String(cfg.lora[k]);
  });

  renderPresetsUi();
  renderRoleAndIdentity();
  renderLedModeUi();
  renderSensors();
  renderControls();
  if (currentStep === 4) renderReview();
}

function renderPresetsUi() {
  document.querySelectorAll('.preset-btn').forEach((btn) => {
    btn.classList.toggle('active', btn.dataset.preset === activePreset);
  });
}

function renderRoleAndIdentity() {
  $('role-cards').querySelectorAll('.choice-card').forEach((c) => {
    c.classList.toggle('active', c.dataset.role === cfg.role);
  });
  const isGw = cfg.role === 'gateway';
  $('gateway-wifi-box').classList.toggle('hidden', !isGw);
  $('gateway-lora-box').classList.toggle('hidden', !isGw);
  $('sw-lora').setAttribute('aria-checked', cfg.lora.enabled ? 'true' : 'false');
  $('lora-fields').classList.toggle('hidden', !cfg.lora.enabled);
}

function validateConfig(scope = 'all') {
  const errs = [];
  if (scope === 'step2' || scope === 'all') {
    if (!cfg.node_id) errs.push('Enter a Board Name (e.g. gateway or room1).');
    else if (cfg.node_id.length > 15 || /\s/.test(cfg.node_id)) errs.push('Board Name must be 1–15 chars with no spaces.');

    if (!cfg.cluster_id) errs.push('Enter a Group Name (e.g. home).');
    else if (cfg.cluster_id.length > 15 || /\s/.test(cfg.cluster_id)) errs.push('Group Name must be 1–15 chars with no spaces.');

    if (cfg.role === 'gateway') {
      if (!cfg.ap_ssid.trim()) errs.push('Enter a Hub Wi-Fi Name (SSID).');
      if (cfg.ap_password && cfg.ap_password.length < 8) errs.push('Hub Wi-Fi Password must be blank (open) or at least 8 characters.');
    }
  }

  const usedPins = new Map();
  const claim = (pin, tag, label, needOut) => {
    const valid = needOut
      ? OUTPUT_PINS.some((p) => p.pin === pin)
      : INPUT_PINS.some((p) => p.pin === pin);
    if (!valid) {
      errs.push(`${label}: GPIO ${pin} cannot be used${needOut ? ' as an output' : ''}.`);
      return;
    }
    if (usedPins.has(pin)) {
      if (tag !== 'exclusive' && usedPins.get(pin) === tag) return;
      errs.push(`${label}: GPIO ${pin} is already used by "${usedPins.get(pin + '_name')}".`);
      return;
    }
    usedPins.set(pin, tag);
    usedPins.set(pin + '_name', label);
  };

  if (cfg.status_led_pin >= 0) claim(cfg.status_led_pin, 'exclusive', 'Status Blink LED', true);

  if (cfg.role === 'gateway' && cfg.lora.enabled) {
    claim(cfg.lora.sck, 'exclusive', 'LoRa SCK', true);
    claim(cfg.lora.miso, 'exclusive', 'LoRa MISO', false);
    claim(cfg.lora.mosi, 'exclusive', 'LoRa MOSI', true);
    claim(cfg.lora.ss, 'exclusive', 'LoRa NSS', true);
    claim(cfg.lora.dio0, 'exclusive', 'LoRa DIO0', false);
    claim(cfg.lora.rst, 'exclusive', 'LoRa RST', true);
    if (cfg.lora.chip === 'sx1262') claim(cfg.lora.busy, 'exclusive', 'LoRa BUSY', false);
  }

  if (scope === 'step3' || scope === 'all') {
    const keys = new Set();
    cfg.sensors.forEach((s, i) => {
      const lbl = s.key || `Sensor #${i + 1}`;
      if (!s.key || s.key.length > 15 || /\s/.test(s.key)) errs.push(`Sensor #${i + 1}: Name must be 1–15 chars with no spaces.`);
      else if (keys.has(s.key)) errs.push(`Duplicate name "${s.key}" — each sensor and switch needs a unique name.`);
      keys.add(s.key);

      if (s.kind.startsWith('dht11_')) claim(s.pin, 'dht11', lbl, true);
      else if (s.kind.startsWith('dht22_')) claim(s.pin, 'dht22', lbl, true);
      else if (s.kind.startsWith('bmp280_') || s.kind.startsWith('bme280_')) {
        if (s.pin === s.pin2) errs.push(`${lbl}: SDA and SCL must be different pins.`);
        claim(s.pin, 'i2c_sda', `${lbl} SDA`, true);
        claim(s.pin2, 'i2c_scl', `${lbl} SCL`, true);
      } else if (s.kind === 'ultrasonic_cm') {
        claim(s.pin, 'exclusive', `${lbl} Trig`, true);
        claim(s.pin2, 'exclusive', `${lbl} Echo`, false);
      } else {
        claim(s.pin, 'exclusive', lbl, false);
      }
    });

    const pwmCh = new Set();
    cfg.controls.forEach((c, i) => {
      const lbl = c.key || `Switch #${i + 1}`;
      if (!c.key || c.key.length > 15 || /\s/.test(c.key)) errs.push(`Switch #${i + 1}: Name must be 1–15 chars with no spaces.`);
      else if (keys.has(c.key)) errs.push(`Duplicate name "${c.key}" — each sensor and switch needs a unique name.`);
      keys.add(c.key);

      claim(c.pin, 'exclusive', lbl, true);
      if (c.mode === 'range') {
        if (pwmCh.has(c.pwm_channel)) errs.push(`${lbl}: PWM channel ${c.pwm_channel} is already used by another slider.`);
        pwmCh.add(c.pwm_channel);
      }
    });
  }

  return errs;
}

function showStepErr(elId, errs) {
  const el = $(elId);
  if (!errs.length) {
    el.classList.add('hidden');
    el.innerHTML = '';
    return true;
  }
  el.classList.remove('hidden');
  el.innerHTML = errs.map((e) => `• ${esc(e)}`).join('<br>');
  return false;
}

function addSensorFromPicker() {
  const kind = $('sensor-picker').value;
  if (cfg.sensors.length >= 8) { toast('Maximum 8 sensors per board.'); return; }
  const push = (s) => { if (cfg.sensors.length < 8) cfg.sensors.push(s); };
  const pin4 = freeOutputPin(4);

  if (kind === 'dht11') {
    push({ key: uniqueKey('temp'), kind: 'dht11_temp', pin: pin4, pin2: -1, param: 0, pullup: false, deadband: 0.5, poll_ms: 3000, scale: 1, offset: 0, unit: 'C' });
    push({ key: uniqueKey('hum'), kind: 'dht11_hum', pin: pin4, pin2: -1, param: 0, pullup: false, deadband: 1.0, poll_ms: 3000, scale: 1, offset: 0, unit: '%' });
  } else if (kind === 'dht22') {
    push({ key: uniqueKey('temp'), kind: 'dht22_temp', pin: pin4, pin2: -1, param: 0, pullup: false, deadband: 0.5, poll_ms: 3000, scale: 1, offset: 0, unit: 'C' });
    push({ key: uniqueKey('hum'), kind: 'dht22_hum', pin: pin4, pin2: -1, param: 0, pullup: false, deadband: 1.0, poll_ms: 3000, scale: 1, offset: 0, unit: '%' });
  } else if (kind === 'bmp280') {
    push({ key: uniqueKey('temp'), kind: 'bmp280_temp', pin: 21, pin2: 22, param: 0, pullup: false, deadband: 0.3, poll_ms: 2000, scale: 1, offset: 0, unit: 'C' });
    push({ key: uniqueKey('press'), kind: 'bmp280_press', pin: 21, pin2: 22, param: 0, pullup: false, deadband: 0.5, poll_ms: 2000, scale: 1, offset: 0, unit: 'hPa' });
  } else if (kind === 'bme280') {
    push({ key: uniqueKey('temp'), kind: 'bmp280_temp', pin: 21, pin2: 22, param: 0, pullup: false, deadband: 0.3, poll_ms: 2000, scale: 1, offset: 0, unit: 'C' });
    push({ key: uniqueKey('hum'), kind: 'bme280_hum', pin: 21, pin2: 22, param: 0, pullup: false, deadband: 1.0, poll_ms: 2000, scale: 1, offset: 0, unit: '%' });
    push({ key: uniqueKey('press'), kind: 'bmp280_press', pin: 21, pin2: 22, param: 0, pullup: false, deadband: 0.5, poll_ms: 2000, scale: 1, offset: 0, unit: 'hPa' });
  } else if (kind === 'ultrasonic') {
    push({ key: uniqueKey('dist_cm'), kind: 'ultrasonic_cm', pin: freeOutputPin(5), pin2: freeOutputPin(18), param: 0, pullup: false, deadband: 1.0, poll_ms: 1000, scale: 1, offset: 0, unit: 'cm' });
  } else if (kind === 'digital') {
    push({ key: uniqueKey('button'), kind: 'digital', pin: freeOutputPin(32), pin2: -1, param: 0, pullup: true, deadband: 0.5, poll_ms: 500, scale: 1, offset: 0, unit: '' });
  } else if (kind === 'analog_pct') {
    push({ key: uniqueKey('sensor'), kind: 'analog_pct', pin: 34, pin2: -1, param: 0, pullup: false, deadband: 1.0, poll_ms: 1500, scale: 1, offset: 0, unit: '%' });
  } else if (kind === 'analog_raw') {
    push({ key: uniqueKey('adc'), kind: 'analog_raw', pin: 34, pin2: -1, param: 0, pullup: false, deadband: 20, poll_ms: 1000, scale: 1, offset: 0, unit: '' });
  }
  renderSensors();
}

function renderSensors() {
  const root = $('sensors-list');
  root.innerHTML = '';
  if (!cfg.sensors.length) {
    root.innerHTML = '<div class="empty-box">No sensors added (optional).</div>';
    showStepErr('step3-err', validateConfig('step3'));
    return;
  }

  cfg.sensors.forEach((s, idx) => {
    const meta = SENSOR_META[s.kind] || SENSOR_META.analog_raw;
    const card = document.createElement('div');
    card.className = 'item-card';

    let pinFields = '';
    if (meta.pins === 'i2c') {
      pinFields = `
        <div class="field"><label>SDA Pin</label><select data-f="pin"></select></div>
        <div class="field"><label>SCL Pin</label><select data-f="pin2"></select></div>
        <div class="field"><label>I2C Address</label>
          <select data-f="param">
            <option value="0">Auto (0x76 / 0x77)</option>
            <option value="118">0x76</option>
            <option value="119">0x77</option>
          </select>
        </div>`;
    } else if (meta.pins === 'ultra') {
      pinFields = `
        <div class="field"><label>Trig Pin</label><select data-f="pin"></select></div>
        <div class="field"><label>Echo Pin</label><select data-f="pin2"></select></div>`;
    } else if (meta.pins === 'dht') {
      pinFields = `<div class="field"><label>Data Pin</label><select data-f="pin"></select></div>`;
    } else {
      pinFields = `
        <div class="field"><label>Input Pin</label><select data-f="pin"></select></div>
        ${s.kind === 'digital' ? '<div class="field"><label>Internal Pull-up</label><div style="padding-top:6px"><button type="button" role="switch" class="sw" data-f="pullup"></button></div></div>' : ''}`;
    }

    card.innerHTML = `
      <div class="row">
        <strong style="font-size:0.85rem">${esc(meta.label)}</strong>
        <button type="button" class="btn btn-danger btn-sm" data-rm="${idx}">${TRASH_SVG} Remove</button>
      </div>
      <div class="wiring-box"><strong>Wiring:</strong> ${esc(meta.wiring)}</div>
      <div class="form-grid">
        <div class="field">
          <label>Name on Dashboard</label>
          <input type="text" maxlength="15" data-f="key" value="${esc(s.key)}">
        </div>
        ${pinFields}
      </div>
      <details>
        <summary>More settings (unit, interval, calibration)</summary>
        <div class="form-grid" style="margin-top:10px">
          <div class="field"><label>Unit</label><input type="text" maxlength="7" data-f="unit" value="${esc(s.unit || '')}" placeholder="${esc(meta.unit)}"></div>
          <div class="field"><label>Min Change (Deadband)</label><input type="number" step="0.1" min="0" data-f="deadband" value="${s.deadband}"></div>
          <div class="field"><label>Read Every (ms)</label><input type="number" step="100" min="100" data-f="poll_ms" value="${s.poll_ms}"></div>
          <div class="field"><label>Scale</label><input type="number" step="0.01" data-f="scale" value="${s.scale}"></div>
          <div class="field"><label>Offset</label><input type="number" step="0.1" data-f="offset" value="${s.offset}"></div>
        </div>
      </details>`;

    const pinSel = card.querySelector('select[data-f="pin"]');
    if (pinSel) {
      populatePinSelect(pinSel, meta.pins === 'in' ? INPUT_PINS : OUTPUT_PINS);
      pinSel.value = String(s.pin);
      pinSel.onchange = (e) => {
        s.pin = Number(e.target.value);
        releaseGpio2StatusIfNeeded(s.pin, s.key || 'Sensor');
        showStepErr('step3-err', validateConfig('step3'));
      };
    }
    const pin2Sel = card.querySelector('select[data-f="pin2"]');
    if (pin2Sel) {
      populatePinSelect(pin2Sel, meta.pins === 'ultra' ? INPUT_PINS : OUTPUT_PINS);
      pin2Sel.value = String(s.pin2);
      pin2Sel.onchange = (e) => {
        s.pin2 = Number(e.target.value);
        releaseGpio2StatusIfNeeded(s.pin2, s.key || 'Sensor');
        showStepErr('step3-err', validateConfig('step3'));
      };
    }
    const paramSel = card.querySelector('select[data-f="param"]');
    if (paramSel) {
      paramSel.value = String(s.param || 0);
      paramSel.onchange = (e) => { s.param = Number(e.target.value); };
    }
    const pullBtn = card.querySelector('button[data-f="pullup"]');
    if (pullBtn) {
      pullBtn.setAttribute('aria-checked', s.pullup ? 'true' : 'false');
      pullBtn.onclick = () => {
        s.pullup = !s.pullup;
        pullBtn.setAttribute('aria-checked', s.pullup ? 'true' : 'false');
      };
    }

    card.querySelector('input[data-f="key"]').oninput = (e) => {
      s.key = sanitizeKey(e.target.value);
      showStepErr('step3-err', validateConfig('step3'));
    };
    card.querySelector('input[data-f="unit"]').oninput = (e) => { s.unit = e.target.value.trim(); };
    card.querySelector('input[data-f="deadband"]').oninput = (e) => { s.deadband = Number(e.target.value) || 0; };
    card.querySelector('input[data-f="poll_ms"]').oninput = (e) => { s.poll_ms = Math.max(100, Number(e.target.value) || 1000); };
    card.querySelector('input[data-f="scale"]').oninput = (e) => { s.scale = Number(e.target.value) || 1; };
    card.querySelector('input[data-f="offset"]').oninput = (e) => { s.offset = Number(e.target.value) || 0; };
    card.querySelector('button[data-rm]').onclick = () => {
      cfg.sensors.splice(idx, 1);
      renderSensors();
      renderLedModeUi();
    };

    root.appendChild(card);
  });
  showStepErr('step3-err', validateConfig('step3'));
}

function addControl(mode) {
  if (cfg.controls.length >= 8) { toast('Maximum 8 controls per board.'); return; }
  const pin = freeOutputPin(mode === 'binary' && cfg.status_led_pin !== 2 ? 2 : null);
  let ch = 0;
  if (mode === 'range') {
    const usedCh = new Set(cfg.controls.filter((c) => c.mode === 'range').map((c) => c.pwm_channel));
    while (usedCh.has(ch) && ch < 15) ch++;
  }
  cfg.controls.push({
    key: uniqueKey(mode === 'range' ? 'fan' : (pin === 2 ? 'led' : 'switch')),
    mode,
    pin,
    active_low: false,
    safe_boot: 0,
    post_timer: 0,
    pwm_channel: ch,
    pwm_freq_hz: 5000,
    min_duty: 0,
    max_duty: 255,
    max_duration_ms: 86400000,
  });
  renderControls();
  renderLedModeUi();
}

function renderControls() {
  const root = $('controls-list');
  root.innerHTML = '';
  if (!cfg.controls.length) {
    root.innerHTML = '<div class="empty-box">No switches or sliders added (optional).</div>';
    showStepErr('step3-err', validateConfig('step3'));
    return;
  }

  cfg.controls.forEach((c, idx) => {
    const isRange = c.mode === 'range';
    const card = document.createElement('div');
    card.className = 'item-card';
    card.innerHTML = `
      <div class="row">
        <strong style="font-size:0.85rem">${isRange ? 'Slider (0–100%)' : 'On / Off Switch (+ Timer)'}</strong>
        <button type="button" class="btn btn-danger btn-sm" data-rm="${idx}">${TRASH_SVG} Remove</button>
      </div>
      <div class="form-grid">
        <div class="field">
          <label>Name on Dashboard</label>
          <input type="text" maxlength="15" data-f="key" value="${esc(c.key)}">
        </div>
        <div class="field">
          <label>Output Pin</label>
          <select data-f="pin"></select>
        </div>
      </div>
      <div class="row-start">
        <button type="button" role="switch" class="sw" data-f="active_low"></button>
        <span class="help">Active-Low Relay (turn on only if your relay triggers on LOW)</span>
      </div>
      <details>
        <summary>More settings (power-on state, after-timer, PWM)</summary>
        <div class="form-grid" style="margin-top:10px">
          <div class="field"><label>Start Value (${isRange ? '0–100%' : '0 = OFF, 1 = ON'})</label><input type="number" data-f="safe_boot" value="${c.safe_boot}"></div>
          <div class="field"><label>After-Timer Value</label><input type="number" data-f="post_timer" value="${c.post_timer}"></div>
          ${isRange ? `
            <div class="field"><label>PWM Channel (0–15)</label><input type="number" min="0" max="15" data-f="pwm_channel" value="${c.pwm_channel}"></div>
            <div class="field"><label>PWM Frequency (Hz)</label><input type="number" min="100" max="40000" data-f="pwm_freq_hz" value="${c.pwm_freq_hz}"></div>
            <div class="field"><label>Min Duty (0–255)</label><input type="number" min="0" max="255" data-f="min_duty" value="${c.min_duty}"></div>
            <div class="field"><label>Max Duty (0–255)</label><input type="number" min="0" max="255" data-f="max_duty" value="${c.max_duty}"></div>
          ` : ''}
        </div>
      </details>`;

    const pinSel = card.querySelector('select[data-f="pin"]');
    populatePinSelect(pinSel, OUTPUT_PINS);
    pinSel.value = String(c.pin);
    pinSel.onchange = (e) => {
      c.pin = Number(e.target.value);
      releaseGpio2StatusIfNeeded(c.pin, c.key || 'Switch');
      renderLedModeUi();
      showStepErr('step3-err', validateConfig('step3'));
    };

    const alSw = card.querySelector('button[data-f="active_low"]');
    alSw.setAttribute('aria-checked', c.active_low ? 'true' : 'false');
    alSw.onclick = () => {
      c.active_low = !c.active_low;
      alSw.setAttribute('aria-checked', c.active_low ? 'true' : 'false');
    };

    card.querySelector('input[data-f="key"]').oninput = (e) => {
      c.key = sanitizeKey(e.target.value);
      showStepErr('step3-err', validateConfig('step3'));
    };
    card.querySelector('input[data-f="safe_boot"]').oninput = (e) => { c.safe_boot = Number(e.target.value) || 0; };
    card.querySelector('input[data-f="post_timer"]').oninput = (e) => { c.post_timer = Number(e.target.value) || 0; };
    if (isRange) {
      card.querySelector('input[data-f="pwm_channel"]').oninput = (e) => {
        c.pwm_channel = Number(e.target.value) || 0;
        showStepErr('step3-err', validateConfig('step3'));
      };
      card.querySelector('input[data-f="pwm_freq_hz"]').oninput = (e) => { c.pwm_freq_hz = Number(e.target.value) || 5000; };
      card.querySelector('input[data-f="min_duty"]').oninput = (e) => { c.min_duty = Number(e.target.value) || 0; };
      card.querySelector('input[data-f="max_duty"]').oninput = (e) => { c.max_duty = Number(e.target.value) || 255; };
    }
    card.querySelector('button[data-rm]').onclick = () => {
      cfg.controls.splice(idx, 1);
      renderControls();
      renderLedModeUi();
    };
    root.appendChild(card);
  });
  showStepErr('step3-err', validateConfig('step3'));
}

function renderReview() {
  const ledLabel = getLedMode() === 'status' ? 'Status Blink (GPIO 2)'
    : getLedMode() === 'control' ? 'Dashboard Switch (GPIO 2)'
    : 'Off / Free';
  const items = [
    ['Role', cfg.role === 'gateway' ? `Main Hub (Wi-Fi: ${cfg.ap_ssid || '?'})` : 'Wireless Node (Edge)'],
    ['Board & Group', `${cfg.node_id || '?'} · ${cfg.cluster_id || '?'}`],
    ['Built-in Blue LED', ledLabel],
    ['Parts', `${cfg.controls.length} switch(es), ${cfg.sensors.length} sensor(s)`],
  ];
  $('review-summary').innerHTML = items.map(([k, v]) => `
    <div class="summary-item">
      <div class="summary-k">${esc(k)}</div>
      <div class="summary-v">${esc(v)}</div>
    </div>`).join('');

  const errs = validateConfig('all');
  if (!selectedPort) errs.push('Select a USB port above before uploading.');
  if (!pioAvailable) errs.push('PlatformIO (`pio`) was not found on PATH.');
  showStepErr('step4-err', errs);
  updateTopPortBadge();
}

async function refreshPorts() {
  try {
    const r = await fetch('/api/ports');
    const data = await r.json();
    pioAvailable = !!data.pio_available;
    systemPorts = data.ports || [];

    const sel = $('usb-port');
    const prev = selectedPort || sel.value;
    sel.innerHTML = '';
    if (!systemPorts.length) {
      const o = document.createElement('option');
      o.value = '';
      o.textContent = 'No ESP32 USB board detected — plug in cable & click Refresh';
      sel.appendChild(o);
      selectedPort = '';
    } else {
      systemPorts.forEach((p) => {
        const o = document.createElement('option');
        o.value = p.port;
        o.textContent = p.description && p.description !== p.port ? `${p.port} — ${p.description}` : p.port;
        sel.appendChild(o);
      });
      selectedPort = systemPorts.some((p) => p.port === prev) ? prev : systemPorts[0].port;
      sel.value = selectedPort;
    }
    updateTopPortBadge();
    if (currentStep === 4) renderReview();
  } catch (_) {
    toast('Could not query serial ports.');
  }
}

function updateTopPortBadge() {
  const b = $('top-port-badge');
  const txt = $('top-port-text');
  if (selectedPort) {
    txt.textContent = selectedPort;
    b.className = 'badge ok';
  } else {
    txt.textContent = 'No USB selected';
    b.className = 'badge warn';
  }
  $('pio-cmd-preview').textContent = selectedPort
    ? `Port: ${selectedPort}`
    : 'Pick a USB port above to upload';
}

async function detectPortViaWebSerial() {
  if (!('serial' in navigator)) {
    toast('Browser USB matching requires Chrome, Edge, or Brave.');
    return;
  }
  try {
    webSerialPort = await navigator.serial.requestPort();
    const info = webSerialPort.getInfo ? webSerialPort.getInfo() : {};
    await refreshPorts();
    if (info.usbVendorId !== undefined) {
      const match = systemPorts.find(
        (p) => p.vid === info.usbVendorId && (info.usbProductId === undefined || p.pid === info.usbProductId),
      );
      if (match) {
        selectedPort = match.port;
        $('usb-port').value = match.port;
        updateTopPortBadge();
        if (currentStep === 4) renderReview();
        toast(`Matched ${match.port}`);
        return;
      }
    }
    toast('USB device authorized.');
  } catch (e) {
    if (e.name !== 'NotFoundError') toast(`USB error: ${e.message}`);
  }
}

function appendTerm(el, text, cls = '') {
  const span = document.createElement('span');
  span.className = `log-line ${cls}`;
  if (el === $('serial-terminal') && $('chk-timestamps').checked) {
    const ts = document.createElement('span');
    ts.className = 'log-ts';
    ts.textContent = new Date().toLocaleTimeString([], { hour12: false });
    span.appendChild(ts);
  }
  span.appendChild(document.createTextNode(text));
  el.appendChild(span);
  while (el.childNodes.length > 600) el.removeChild(el.firstChild);
  if (el !== $('serial-terminal') || $('chk-autoscroll').checked) {
    el.scrollTop = el.scrollHeight;
  }
}

async function runPio(upload) {
  const errs = validateConfig('all');
  if (upload && !selectedPort) errs.push('Select a USB port before uploading.');
  if (!showStepErr('step4-err', errs)) {
    toast('Fix the highlighted issues first.');
    return;
  }

  $('flash-ok-banner').classList.add('hidden');
  const wasMonitoring = !!monReader;
  if (upload && (wasMonitoring || (webSerialPort && (webSerialPort.readable || webSerialPort.writable)))) {
    await disconnectMonitor();
  }

  const logEl = $('flash-log');
  logEl.classList.remove('hidden');
  logEl.innerHTML = '';
  $('btn-pio-flash').disabled = true;
  $('btn-pio-build').disabled = true;

  try {
    const endpoint = upload ? '/api/flash' : '/api/build';
    const resp = await fetch(endpoint, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ config: cfg, port: selectedPort }),
    });

    if (!resp.ok || !resp.body) {
      const errJson = await resp.json().catch(() => ({ error: 'Server request failed' }));
      appendTerm(logEl, `[ERROR] ${errJson.error || 'Failed'}`, 'log-err');
      toast(errJson.error || 'Operation failed');
      return;
    }

    const reader = resp.body.getReader();
    const decoder = new TextDecoder();
    let buf = '';
    let ok = false;

    while (true) {
      const { value, done } = await reader.read();
      if (done) break;
      buf += decoder.decode(value, { stream: true });
      const blocks = buf.split('\n\n');
      buf = blocks.pop() || '';
      for (const blk of blocks) {
        const lines = blk.split('\n');
        const evtLine = lines.find((l) => l.startsWith('event:'));
        const dataLine = lines.find((l) => l.startsWith('data:'));
        if (!dataLine) continue;
        const evt = evtLine ? evtLine.slice(6).trim() : 'message';
        const data = JSON.parse(dataLine.slice(5).trim());
        if (evt === 'log') {
          const line = data.line || '';
          const cls = line.includes('SUCCESS') ? 'log-ok' : (line.includes('ERROR') || line.includes('FAILED')) ? 'log-err' : '';
          appendTerm(logEl, line, cls);
        } else if (evt === 'done') {
          ok = !!data.ok;
        }
      }
    }

    if (ok) {
      const okBanner = $('flash-ok-banner');
      if (upload) {
        okBanner.innerHTML = cfg.role === 'gateway'
          ? `<strong>Uploaded!</strong> Join Wi-Fi <code>${esc(cfg.ap_ssid)}</code> and open <code>http://mesh.local</code> or <code>http://192.168.4.1</code>.`
          : `<strong>Uploaded!</strong> Power on your Main Hub (<code>${esc(cfg.cluster_id)}</code>) — this node will appear automatically.`;
        okBanner.classList.remove('hidden');
        toast('Uploaded to ESP32!');
        if (wasMonitoring && webSerialPort) {
          await new Promise((r) => setTimeout(r, 400));
          await connectMonitor(true);
        }
      } else {
        okBanner.innerHTML = '<strong>Build verified!</strong> Ready to upload.';
        okBanner.classList.remove('hidden');
        toast('Build succeeded!');
      }
    } else {
      toast('Finished with errors — check the log.');
    }
  } finally {
    $('btn-pio-flash').disabled = false;
    $('btn-pio-build').disabled = false;
  }
}

function updateMonitorUi(connected) {
  $('mon-dot').style.background = connected ? '#22c55e' : 'currentColor';
  $('btn-mon-connect').textContent = connected ? 'Disconnect Monitor' : 'Connect Monitor';
}

async function connectMonitor(reuseExisting = false) {
  if (!('serial' in navigator)) {
    toast('Serial Monitor requires Chrome, Edge, or Brave.');
    return;
  }
  if (monReader) {
    await disconnectMonitor();
    return;
  }
  try {
    if (!reuseExisting || !webSerialPort) {
      webSerialPort = await navigator.serial.requestPort();
    }
    if (!webSerialPort.readable || !webSerialPort.writable) {
      await webSerialPort.open({ baudRate: 115200 });
    }
    updateMonitorUi(true);
    appendTerm($('serial-terminal'), '--- Serial Monitor connected (115200 baud) ---', 'log-info');
    monReading = true;
    monReader = webSerialPort.readable.getReader();
    const decoder = new TextDecoder();
    while (monReading) {
      const { value, done } = await monReader.read();
      if (done) break;
      if (!value) continue;
      monLineBuf += decoder.decode(value, { stream: true });
      let nl;
      while ((nl = monLineBuf.indexOf('\n')) >= 0) {
        const line = monLineBuf.slice(0, nl).replace(/\r/g, '');
        monLineBuf = monLineBuf.slice(nl + 1);
        const cls = line.includes('[READY]') ? 'log-ok'
          : (line.includes('[FAULT]') || line.includes('[WARN]')) ? 'log-err'
          : line.includes('[AP]') ? 'log-info' : '';
        appendTerm($('serial-terminal'), line, cls);
        const apMatch = line.match(/\[AP\]\s+SSID=([^\s]+)\s+IP=([^\s]+)/);
        if (apMatch) {
          const box = $('ap-ready-alert');
          box.innerHTML = `<strong>Gateway Wi-Fi Ready:</strong> Join <code>${esc(apMatch[1])}</code> and open <code>http://mesh.local</code> or <code>http://${esc(apMatch[2])}</code>.`;
          box.classList.remove('hidden');
        }
      }
    }
  } catch (e) {
    if (e.name !== 'NotFoundError') toast(`Serial Monitor: ${e.message}`);
  } finally {
    if (monReader) {
      try { monReader.releaseLock(); } catch (_) {}
      monReader = null;
    }
    monReading = false;
    updateMonitorUi(false);
  }
}

async function disconnectMonitor() {
  monReading = false;
  try { if (monReader) await monReader.cancel(); } catch (_) {}
  try { if (monReader) monReader.releaseLock(); } catch (_) {}
  try { if (monWriter) monWriter.releaseLock(); } catch (_) {}
  monReader = null;
  monWriter = null;
  try { if (webSerialPort && (webSerialPort.readable || webSerialPort.writable)) await webSerialPort.close(); } catch (_) {}
  updateMonitorUi(false);
}

async function init() {
  const chSel = $('cfg-wifi-ch');
  for (let ch = 1; ch <= 13; ch++) {
    const o = document.createElement('option');
    o.value = String(ch);
    o.textContent = `Channel ${ch}${ch === 6 ? ' (Default)' : ''}`;
    chSel.appendChild(o);
  }

  populatePinSelect($('cfg-status-led'), OUTPUT_PINS, true);
  populatePinSelect($('lora-sck'), OUTPUT_PINS);
  populatePinSelect($('lora-miso'), INPUT_PINS);
  populatePinSelect($('lora-mosi'), OUTPUT_PINS);
  populatePinSelect($('lora-ss'), OUTPUT_PINS);
  populatePinSelect($('lora-dio0'), INPUT_PINS);
  populatePinSelect($('lora-rst'), OUTPUT_PINS);
  populatePinSelect($('lora-busy'), INPUT_PINS, true);

  document.querySelectorAll('.step-pill').forEach((b) => {
    b.onclick = () => goToStep(Number(b.dataset.step));
  });
  $('btn-jump-monitor').onclick = () => {
    goToStep(4);
    $('monitor-details').open = true;
    setTimeout(() => $('monitor-card').scrollIntoView({ behavior: 'smooth' }), 80);
  };

  document.querySelectorAll('.preset-btn').forEach((btn) => {
    btn.onclick = () => {
      activePreset = btn.dataset.preset;
      cfg = makeDefaultConfig(activePreset);
      syncFormFromConfig();
      toast(`Selected "${btn.querySelector('strong').textContent}"`);
    };
  });

  $('role-cards').querySelectorAll('.choice-card').forEach((c) => {
    c.onclick = () => {
      activePreset = '';
      cfg.role = c.dataset.role;
      renderPresetsUi();
      renderRoleAndIdentity();
    };
  });

  $('led-mode-group').querySelectorAll('.seg-btn').forEach((b) => {
    b.onclick = () => setLedMode(b.dataset.ledMode);
  });

  $('usb-port').onchange = (e) => {
    selectedPort = e.target.value;
    updateTopPortBadge();
    if (currentStep === 4) renderReview();
  };
  $('btn-refresh-ports').onclick = refreshPorts;
  $('btn-detect-webserial').onclick = detectPortViaWebSerial;

  $('cfg-node-id').oninput = (e) => { cfg.node_id = sanitizeKey(e.target.value); };
  $('cfg-cluster-id').oninput = (e) => { cfg.cluster_id = sanitizeKey(e.target.value); };
  $('cfg-wifi-ch').onchange = (e) => { cfg.wifi_channel = Number(e.target.value); };
  $('cfg-status-led').onchange = (e) => {
    cfg.status_led_pin = Number(e.target.value);
    renderLedModeUi();
  };
  $('cfg-ap-ssid').oninput = (e) => { cfg.ap_ssid = e.target.value; };
  $('cfg-ap-pass').oninput = (e) => { cfg.ap_password = e.target.value; };

  $('sw-lora').onclick = () => { cfg.lora.enabled = !cfg.lora.enabled; renderRoleAndIdentity(); };
  $('lora-chip').onchange = (e) => { cfg.lora.chip = e.target.value; };
  $('lora-freq').oninput = (e) => { cfg.lora.freq_mhz = Number(e.target.value) || 433.0; };
  $('lora-sf').oninput = (e) => { cfg.lora.sf = Number(e.target.value) || 9; };
  $('lora-txp').oninput = (e) => { cfg.lora.tx_power = Number(e.target.value) || 17; };
  ['sck', 'miso', 'mosi', 'ss', 'dio0', 'rst', 'busy'].forEach((k) => {
    $(`lora-${k}`).onchange = (e) => { cfg.lora[k] = Number(e.target.value); };
  });

  $('btn-next-1').onclick = () => goToStep(2);
  $('btn-back-2').onclick = () => goToStep(1);
  $('btn-next-2').onclick = () => {
    if (showStepErr('step2-err', validateConfig('step2'))) goToStep(3);
  };
  $('btn-back-3').onclick = () => goToStep(2);
  $('btn-next-3').onclick = () => {
    if (showStepErr('step3-err', validateConfig('step3'))) goToStep(4);
  };
  $('btn-back-4').onclick = () => goToStep(3);
  $('btn-start-over').onclick = () => {
    activePreset = 'led_switch';
    cfg = makeDefaultConfig('led_switch');
    $('flash-ok-banner').classList.add('hidden');
    $('flash-log').classList.add('hidden');
    syncFormFromConfig();
    goToStep(1);
  };

  $('btn-add-sensor').onclick = addSensorFromPicker;
  $('btn-add-binary').onclick = () => addControl('binary');
  $('btn-add-range').onclick = () => addControl('range');

  $('btn-pio-build').onclick = () => runPio(false);
  $('btn-pio-flash').onclick = () => runPio(true);

  $('btn-mon-connect').onclick = () => connectMonitor(false);
  $('btn-mon-clear').onclick = () => { $('serial-terminal').innerHTML = ''; };
  $('serial-send-form').onsubmit = async (e) => {
    e.preventDefault();
    const txt = $('serial-send-input').value;
    if (!txt.trim() || !webSerialPort || !webSerialPort.writable) {
      toast('Connect the Serial Monitor first.');
      return;
    }
    if (!monWriter) monWriter = webSerialPort.writable.getWriter();
    await monWriter.write(new TextEncoder().encode(`${txt}\n`));
    appendTerm($('serial-terminal'), `> ${txt}`, 'log-info');
    $('serial-send-input').value = '';
  };

  try {
    const r = await fetch('/api/config');
    const data = await r.json();
    if (data && data.exists && data.config) {
      activePreset = '';
      cfg = { ...makeDefaultConfig('led_switch'), ...data.config };
      $('loaded-badge').classList.remove('hidden');
    }
  } catch (_) {}

  syncFormFromConfig();
  await refreshPorts();
}

init();
