#ifdef ARDUINO

#include "RadioLibLoRaTransport.h"

#include <cstring>
#include "MeshTypes.h"

namespace meshcore {

RadioLibLoRaTransport* RadioLibLoRaTransport::instance_ = nullptr;

RadioLibLoRaTransport::~RadioLibLoRaTransport() {
  end();
}

void IRAM_ATTR RadioLibLoRaTransport::onDio0Rise() {
  if (instance_) {
    instance_->rxFlag_ = true;
  }
}

bool RadioLibLoRaTransport::begin(const LoRaConfig& cfg) {
  end();
  if (!cfg.enabled || cfg.chip == LoRaRadioChip::None) {
    return false;
  }

  cfg_ = cfg;
  SPI.begin(cfg.sck, cfg.miso, cfg.mosi, cfg.ss);
  module_ = new Module(cfg.ss, cfg.dio0, cfg.rst, cfg.busy);

  int16_t state = RADIOLIB_ERR_UNKNOWN;
  switch (cfg.chip) {
    case LoRaRadioChip::SX1278:
      sx1278_ = new SX1278(module_);
      state = sx1278_->begin(cfg.freq_mhz, cfg.bandwidth_khz, cfg.spreading_factor,
                             cfg.coding_rate, RADIOLIB_SX127X_SYNC_WORD, cfg.tx_power_dbm);
      if (state == RADIOLIB_ERR_NONE) {
        sx1278_->setCRC(true);
        instance_ = this;
        sx1278_->setPacketReceivedAction(onDio0Rise);
      }
      break;

    case LoRaRadioChip::SX1276:
      sx1276_ = new SX1276(module_);
      state = sx1276_->begin(cfg.freq_mhz, cfg.bandwidth_khz, cfg.spreading_factor,
                             cfg.coding_rate, RADIOLIB_SX127X_SYNC_WORD, cfg.tx_power_dbm);
      if (state == RADIOLIB_ERR_NONE) {
        sx1276_->setCRC(true);
        instance_ = this;
        sx1276_->setPacketReceivedAction(onDio0Rise);
      }
      break;

    case LoRaRadioChip::SX1262:
      sx1262_ = new SX1262(module_);
      state = sx1262_->begin(cfg.freq_mhz, cfg.bandwidth_khz, cfg.spreading_factor,
                             cfg.coding_rate, RADIOLIB_SX126X_SYNC_WORD_PRIVATE,
                             cfg.tx_power_dbm);
      if (state == RADIOLIB_ERR_NONE) {
        sx1262_->setCRC(true);
        instance_ = this;
        sx1262_->setPacketReceivedAction(onDio0Rise);
      }
      break;

    default:
      break;
  }

  if (state != RADIOLIB_ERR_NONE) {
    end();
    return false;
  }

  if (startReceive() != RADIOLIB_ERR_NONE) {
    end();
    return false;
  }

  connected_ = true;
  return true;
}

int16_t RadioLibLoRaTransport::startReceive() {
  rxFlag_ = false;
  if (sx1278_) return sx1278_->startReceive();
  if (sx1276_) return sx1276_->startReceive();
  if (sx1262_) return sx1262_->startReceive();
  return RADIOLIB_ERR_UNKNOWN;
}

bool RadioLibLoRaTransport::sendPacket(const uint8_t* data, size_t len) {
  if (!connected_ || !data || len == 0 || len > kLoRaMaxPayload) return false;

  int16_t state = RADIOLIB_ERR_UNKNOWN;
  if (sx1278_) state = sx1278_->transmit(const_cast<uint8_t*>(data), len);
  else if (sx1276_) state = sx1276_->transmit(const_cast<uint8_t*>(data), len);
  else if (sx1262_) state = sx1262_->transmit(const_cast<uint8_t*>(data), len);

  startReceive();
  if (state == RADIOLIB_ERR_NONE) {
    return true;
  }
  if (state == RADIOLIB_ERR_CHIP_NOT_FOUND || state == RADIOLIB_ERR_SPI_CMD_FAILED) {
    connected_ = false;
  }
  return false;
}

bool RadioLibLoRaTransport::pollReceive(uint8_t* outBuf, size_t maxLen, size_t* outLen) {
  if (!connected_ || !rxFlag_ || !outBuf || maxLen == 0) return false;
  rxFlag_ = false;

  size_t pktLen = 0;
  int16_t state = RADIOLIB_ERR_UNKNOWN;

  if (sx1278_) {
    pktLen = sx1278_->getPacketLength();
    if (pktLen > 0 && pktLen <= maxLen) {
      state = sx1278_->readData(outBuf, pktLen);
    }
  } else if (sx1276_) {
    pktLen = sx1276_->getPacketLength();
    if (pktLen > 0 && pktLen <= maxLen) {
      state = sx1276_->readData(outBuf, pktLen);
    }
  } else if (sx1262_) {
    pktLen = sx1262_->getPacketLength();
    if (pktLen > 0 && pktLen <= maxLen) {
      state = sx1262_->readData(outBuf, pktLen);
    }
  }

  startReceive();
  if (state == RADIOLIB_ERR_NONE && pktLen > 0) {
    if (outLen) *outLen = pktLen;
    return true;
  }
  return false;
}

bool RadioLibLoRaTransport::checkLinkHealthy() {
  if (!connected_) return false;
  // Query live SPI register/status without disrupting RX; chip-not-found indicates disconnect.
  int16_t state = RADIOLIB_ERR_NONE;
  if (sx1278_) {
    const float rssi = sx1278_->getRSSI(false);
    if (rssi == 0.0f && sx1278_->getIRQFlags() == 0xFFFF) state = RADIOLIB_ERR_CHIP_NOT_FOUND;
  } else if (sx1276_) {
    const float rssi = sx1276_->getRSSI(false);
    if (rssi == 0.0f && sx1276_->getIRQFlags() == 0xFFFF) state = RADIOLIB_ERR_CHIP_NOT_FOUND;
  } else if (sx1262_) {
    if (sx1262_->getPacketLength() == 0xFFFF) state = RADIOLIB_ERR_CHIP_NOT_FOUND;
  }
  if (state != RADIOLIB_ERR_NONE) {
    connected_ = false;
    return false;
  }
  return true;
}

void RadioLibLoRaTransport::end() {
  connected_ = false;
  rxFlag_ = false;
  if (instance_ == this) instance_ = nullptr;
  delete sx1278_;
  sx1278_ = nullptr;
  delete sx1276_;
  sx1276_ = nullptr;
  delete sx1262_;
  sx1262_ = nullptr;
  delete module_;
  module_ = nullptr;
}

}  // namespace meshcore

#endif  // ARDUINO
