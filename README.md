# Alacer
A low-latency, multi-threaded C++ trading system for BTCUSDT on the Binance Spot Testnet. <br><br>
Alacer maintains a local order book from the Binance depth stream, runs an order-book-imbalance strategy on every update, and routes orders through an order management system (OMS) that tracks positions, working quantity and fills in real time. Threads communicate exclusively through lock-free SPSC queues ([Torus](https://github.com/kobebayliss/torus)), with messages constructed and consumed in place rather than copied.
## Features
- **Local order book** — built from a REST depth snapshot, then kept in sync with the `@depth@100ms` diff stream, with sequence-gap detection (`U`/`u`)
- **Imbalance strategy** — top-5-level bid/ask volume imbalance mapped to a target position, quoting passively at the touch (maker pricing)
- **Order management system** — per-side order maps, working-quantity accounting, average entry price and realized PnL tracking
- **Edge-triggered cancellation** — cancels are sent only when the market regime flips (bullish/neutral/bearish) and are deduplicated per order with a `cancelRequested` flag; a single cancel-all request is used when only one side has working orders
- **Real-time fills** — WebSocket API user-data stream (Ed25519 `session.logon`) delivers `executionReport`s back to the OMS
- **Zero-copy queues** — producers write directly into queue slots (`claim`/`publish`) and consumers read in place (`front`/`pop`), so a 128KB market data slot is never copied
- **Tick-to-order latency measurement** — every order carries the `steady_clock` timestamp of the market update that caused it
- **Backtest mode** — replays recorded market data through the same book and strategy code as live trading
## Architecture
```
depth stream ──► EventHandler ──eventQueue──► OrderBook + Strategy ──intentQueue──► OrderManager ──sendQueue──► OrderSender ──► Binance REST
                                                      ▲                                │  ▲
                                                      └──── atomic<PositionView> ──────┘  │
                                                                                          │
user data stream ──► EventHandler ──────────────────────updateQueue───────────────────────┘
```
| Thread | Responsibility |
|---|---|
| Depth stream | Receives depth diffs, stamps them with `steady_clock::now()` and writes them into `eventQueue` |
| Strategy | Drains `eventQueue`, applies every pending diff to the book, then evaluates the strategy once on the latest state and emits `OrderIntent`s |
| OrderManager | Applies fills/cancels from `updateQueue`, turns intents into `OrderRequest`s with client order IDs, and publishes a `PositionView` snapshot |
| OrderSender | Signs and sends requests to Binance (`POST /api/v3/order`, `DELETE /api/v3/order`, `DELETE /api/v3/openOrders`) |
| User data stream | Parses `executionReport`s into `OrderUpdate`s for the OMS |
## How it works
On each batch of book updates the strategy computes the imbalance over the top 5 levels:
```
imbalance = (bidVolume - askVolume) / (bidVolume + askVolume)
```
Beyond `IMB_THRESHOLD` (0.6) the signal strength is scaled linearly into a target position of up to `MAX_POSITION` (0.4 BTC); a strong sell imbalance targets flat. The strategy compares the target against its current exposure (`held + workingBuy`, read from the OMS's atomic `PositionView`) and only acts when the difference exceeds `MIN_DIFF`, buying at the best bid or selling at the best ask. Orders below `MIN_ORDER_QTY` or Binance's `MIN_NOTIONAL` are never sent.<br><br>
When the regime flips, the strategy sends a single cancel intent for the now-unwanted side. The OMS either cancels each working order on that side individually or, if the other side has nothing working, sends one `DELETE /api/v3/openOrders`.<br><br>
The OMS increments working quantity when an order is sent and releases it on fills, cancels, expiries and rejections, so the strategy never over-commits while orders are in flight. Orders are tracked by side in two `unordered_map`s keyed by client order ID, and `executionReport`s are matched using `C` (the original client ID) for cancels and `c` otherwise.
## Latency
Measured from the moment a depth message is received to the moment its resulting request is handed to the HTTP client (network round trip excluded), on the Binance Spot Testnet:

| Pipeline | Range | Best |
|---|---|---|
| Separate book-updater and strategy threads (`atomic::wait` handoff) | 209–562 µs | 209 µs |
| **Merged book/strategy thread + zero-copy queues** | **145–387 µs** | **33 µs** |

> These are small-sample measurements on a laptop (macOS, no core pinning) and will vary with hardware and system load. Because the REST sender is blocking, bursts of orders can queue behind in-flight requests and report far larger numbers (see limitations).
## Build & Run
**Requirements**
- C++20 compiler and CMake 3.16+
- [cpr](https://github.com/libcpr/cpr), [RapidJSON](https://github.com/Tencent/rapidjson) and OpenSSL (e.g. `brew install cpr rapidjson openssl`)
- [IXWebSocket](https://github.com/machinezone/IXWebSocket) and [stduuid](https://github.com/mariusbancila/stduuid) are fetched automatically by CMake

**Configuration:** create a `.env` in the project root with your Binance Spot Testnet credentials:
```
BINANCE_API_KEY=...
BINANCE_SECRET_KEY=...
BINANCE_ED25519_API_KEY=...
BINANCE_ED25519_PRIVATE_KEY_PATH=keys/ed25519_private.pem
```
The HMAC key signs REST requests; the Ed25519 key is used for the WebSocket API `session.logon`.

**Build and run** from the project root, since file paths are relative:
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/alacer
```
Press Enter to shut down; all open orders are cancelled on exit. Set `BACKTESTING_MODE` in `src/main.cpp` to replay recorded data instead.<br><br>
Output is written to `data/`: `trades.txt` (REST responses with tick-to-order latency), `position.txt` (position snapshot after every update), `updates.txt` (parsed execution reports) and `marketdata.json` (recorded depth data).
## Design Notes
- **Book and strategy share a thread.** The strategy only ever needs the latest book, so instead of handing off through `atomic::wait`/`notify` (a kernel wake-up costing tens to hundreds of µs), the strategy thread applies every queued diff and then evaluates once. This conflates bursts automatically, so stale intermediate states never generate orders.
- **In-place queue access.** `RawMessage` is 128KB. Copying it into and out of the queue (plus zero-initialising a temporary) moved ~384KB per message; writing directly into the claimed slot and reading it in place reduces this to the message's actual length.
- **Single writer per piece of state.** Only the OMS mutates position and order state; the strategy sees a 24-byte `PositionView` snapshot through a `std::atomic`. Message structs are ordered by field size to minimise padding.
- **Claim before register.** The OMS claims a `sendQueue` slot before registering an order or reserving working quantity, so a full queue can never leave an order that is tracked but was never sent.
- **Passive pricing.** Orders join the best bid/ask rather than crossing the spread, paying maker rather than taker fees at the cost of fill certainty.
## Current known limitations
- **Blocking order sender** — each REST call opens a new connection and blocks the sender for a full round trip, so bursts of orders queue up (hundreds of ms observed); a persistent session or WebSocket API order entry is planned
- **REST rejections aren't reported back** — a request rejected at the REST layer produces no `executionReport`, leaving the order `PENDING_NEW` with its working quantity still reserved
- **No reconciliation** — no startup cancel-all, no periodic sync against `/api/v3/openOrders`, and no user-data stream keepalive/reconnect
- **Order stacking** — new orders are placed at the current touch without cancelling older resting orders on the same side, which can leave stale quotes away from the market
- **Liquidity cap fragments passive orders** — order size is capped by a fraction of the opposite top-of-book quantity, which splits passive orders into several small requests
- **Price/quantity formatting** — values are formatted with `std::to_string` rather than rounded to the exchange's tick and lot sizes
- **No fill simulation in backtests** — backtest mode replays the book and strategy only; intents are not executed
- **Busy-spinning threads** — every consumer spins on its queue, occupying a full core each
- **Simplified PnL** — fees are ignored, and the average entry price of an existing balance is initialised to the starting mid price

## Disclaimers
Alacer is a personal research project and runs against the Binance **Spot Testnet** only. It is not financial advice and is not intended for trading real funds. Never commit your `.env` or private keys.
