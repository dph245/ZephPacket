/* SPDX-License-Identifier: MIT */
#include <cassert>
#include <cerrno>
#include <cstddef>
#include <cstdint>

enum { LORA_RADIO_OP_NONE, LORA_RADIO_OP_RX, LORA_RADIO_OP_CONFIG };
enum { LORA_CAD_MODE_LBT };
enum { K_FOREVER };

struct lora_modem_config { struct { int mode; } cad; bool tx; };
using lora_recv_cb = void (*)();
struct lora_radio_data {
    int lock = 0;
    int op = LORA_RADIO_OP_NONE;
    bool configured = false;
    bool irq_stale = false;
    lora_recv_cb rx_cb = nullptr;
    void *rx_cb_user_data = nullptr;
    void *waiter = nullptr;
};
struct device;
struct zp_hw_cad_ops { int (*config_recover)(const device *); };
struct radio_ops { zp_hw_cad_ops candidate_cad; };
struct lora_radio_zc { const radio_ops *ops; bool candidate_locked = false; };
struct device { lora_radio_data *data; lora_radio_zc *zc; };
#define LORA_RADIO_ZC(dev) ((dev)->zc)
#define LOG_DBG(...) (void)who
#define LOG_INF(...) (void)who

static int64_t now;
static int recovery_result, config_result;
static unsigned recovery_calls, config_calls, starts;
static void k_mutex_lock(int *lock, int) { assert((*lock)++ == 0); }
static void k_mutex_unlock(int *lock) { assert(--(*lock) == 0); }
[[maybe_unused]] static int64_t k_uptime_get() { return now; }
[[maybe_unused]] static bool device_is_ready(const device *) { return true; }
static int atomic_get(const int *value) { return *value; }
static void atomic_set(int *value, int replacement) { *value = replacement; }
static bool op_is_rx(int op) { return op == LORA_RADIO_OP_RX; }

static int recover(const device *dev)
{
    assert(dev->data->lock && dev->data->op == LORA_RADIO_OP_CONFIG);
    ++recovery_calls;
    return recovery_result;
}

static int zp_hw_cad_recover(const device *dev, const zp_hw_cad_ops *) { return recover(dev); }

static int apply(const device *dev, const void *)
{
    assert(dev->data->lock && dev->data->op == LORA_RADIO_OP_CONFIG);
    ++config_calls;
    return config_result;
}

static int lora_radio_op_begin(const device *dev, int operation)
{
    if (dev->data->op != LORA_RADIO_OP_NONE) {
        return -EBUSY;
    }
    dev->data->op = operation;
    return 0;
}

static void lora_radio_op_end(const device *dev, int) { dev->data->op = LORA_RADIO_OP_NONE; }
static void zc_rx_cancel(const device *dev) { dev->data->op = LORA_RADIO_OP_NONE; }

static int lora_radio_recv_async(const device *dev, lora_recv_cb, void *)
{
    if (!dev->data->configured) {
        return -EINVAL;
    }
    dev->data->op = LORA_RADIO_OP_RX;
    ++starts;
    return 0;
}

using lora_radio_config_fn = int (*)(const device *, const void *);
int lora_radio_configure(const device *, lora_radio_config_fn, const void *);
int lora_radio_zc_recv_async(const device *, lora_recv_cb, void *);
static void on_rx() {}

class LoRaRadio {
public:
    explicit LoRaRadio(const device *dev) : _dev(dev) {}
    void configure(bool tx);
    void radioMaintenance();
    void recoverRxState();
    void startReceive()
    {
        configure(false);
        _in_recv_mode = lora_radio_zc_recv_async(_dev, on_rx, this) == 0;
    }
    int _in_recv_mode = 1;

private:
    const device *_dev;
    const bool _prefs = true;
    lora_modem_config _last_cfg{};
    bool _config_cached = false, _lbt_off_in_driver = false;
    struct { bool loramac_node = false; } _ops;
    int64_t _rx_recovery_after_ms = 0;
    int _tx_active = 0;
    int _packets_recv = 0, _packets_recv_errors = 0;
    uint32_t _silence_last_report_ms = 0, _agc_last_activity_ms = 0, _agc_rx_count_shadow = 0;

    static void buildModemConfig(lora_modem_config &cfg, bool tx)
    {
        cfg = {{LORA_CAD_MODE_LBT}, tx};
    }
    bool hwConfigure(const lora_modem_config &cfg) { return lora_radio_configure(_dev, apply, &cfg) == 0; }
    void hwCancelReceive() { lora_radio_zc_recv_async(_dev, nullptr, nullptr); }
    static bool configParamsEqual(const lora_modem_config &a, const lora_modem_config &b)
    {
        return a.cad.mode == b.cad.mode && a.tx == b.tx;
    }
    static bool onlyDirectionDiffers(const lora_modem_config &a, const lora_modem_config &b)
    {
        return a.cad.mode == b.cad.mode && a.tx != b.tx;
    }
    bool isReceiving() const { return false; }
    void agcIdleMaintenance(uint32_t) {}
    void imageCalMaintenance(uint32_t) {}
};

// Parameters are unchanged when the driver revokes them outside the Companion executor.
static void asynchronous_lock(device &dev)
{
    dev.data->op = LORA_RADIO_OP_NONE;
    dev.data->configured = false;
    dev.zc->candidate_locked = true;
}

static void scenario(bool chip_recovery)
{
    lora_radio_data data;
    radio_ops ops{{chip_recovery ? recover : nullptr}};
    lora_radio_zc zc{&ops};
    device dev{&data, &zc};
    LoRaRadio radio(&dev);
    recovery_calls = config_calls = starts = 0;
    recovery_result = config_result = 0;
    now = 0;

    radio.startReceive();
    assert(starts == 1 && data.configured && config_calls == 1);
    radio.configure(false);
    assert(config_calls == 1);

    asynchronous_lock(dev);
    recovery_result = -EIO;
    radio.configure(false);
    assert(recovery_calls == 1 && zc.candidate_locked && !data.configured);
    assert(config_calls == 1 && starts == 1);

    // Drive subsequent attempts from normal maintenance, without a packet callback.
    radio.radioMaintenance();
    assert(recovery_calls == 2 && !radio._in_recv_mode);
    now = 999;
    radio.radioMaintenance();
    assert(recovery_calls == 2);

    now = 1000;
    recovery_result = 0;
    config_result = -EIO;
    radio.radioMaintenance();
    assert(recovery_calls == 3 && config_calls == 2);
    assert(zc.candidate_locked && !data.configured && starts == 1);

    now = 2000;
    config_result = 0;
    radio.radioMaintenance();
    assert(recovery_calls == 4 && config_calls == 3);
    assert(!zc.candidate_locked && data.configured && starts == 2 && radio._in_recv_mode);

    // A race that revokes configuration immediately before callback reattachment.
    data.configured = false;
    zc.candidate_locked = true;
    assert(lora_radio_zc_recv_async(&dev, on_rx, nullptr) == -EINVAL);
    assert(starts == 2);
}

int main()
{
    scenario(false);
    scenario(true);
}

#undef LOG_INF
#define LOG_INF(...) (void)0
static uint32_t k_uptime_get_32() { return static_cast<uint32_t>(now); }
#define SILENCE_REPORT_MS 120000U
