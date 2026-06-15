# Backtest Engine

Comprehensive backtesting system for the Polymarket trading bot.

## Overview

The backtest engine allows you to:
- **Historical backtesting**: Replay past market data to validate strategies
- **Data capture**: Record market data during live trading for future analysis
- **Performance metrics**: Track P&L, Sharpe ratio, drawdown, win rate, and timing stats

## Quick Start

### 1. Enable Data Recording

Edit `config/api_keys.json`:
```json
{
  "enable_data_recording": true,
  "data_recording_path": "backtest_data/"
}
```

### 2. Run Live Bot to Capture Data

```bash
./build/polybot 15m momentum
```

Data will be saved to `backtest_data/{market_slug}/events_*.jsonl`

### 3. Run Backtest

```bash
make backtest
./build/backtest_runner config/backtest_config.json
```

## Configuration

Example `config/backtest_config.json`:

```json
{
  "data_path": "backtest_data/bitcoin-jan24-1pm/events.jsonl",

  "strategy": {
    "type": "momentum",
    "position_size": 5.0,
    "take_profit_ticks": 9,
    "stop_loss_ticks": 5
  },

  "simulation": {
    "use_realistic_fills": true,
    "slippage_bps": 0.0,
    "fill_delay_ms": 50
  },

  "capital": {
    "initial_capital": 1000.0,
    "enforce_limits": true
  },

  "output": {
    "directory": "backtest_results/momentum_jan24/",
    "save_results": true,
    "verbose": false
  }
}
```

## Output

Results are saved to the configured output directory:

- `summary.json` - Complete metrics in JSON format
- `trades.csv` - Individual trade records
- `positions.csv` - Position lifecycle data
- `equity_curve.csv` - Capital over time

## Metrics Tracked

- **P&L**: Total profit/loss and return percentage
- **Sharpe Ratio**: Risk-adjusted returns
- **Max Drawdown**: Largest peak-to-trough decline
- **Win Rate**: Percentage of profitable trades
- **Profit Factor**: Gross profit / gross loss
- **Average Position Duration**: Mean time in position

## Implementation Status

✅ Data capture system (DataRecorder)
✅ Backtest data loader
✅ Mock order manager with simplified fills
✅ Backtest engine with strategy evaluation
✅ Performance metrics calculator
✅ Result output (JSON, CSV)
✅ Successfully compiles and builds

## Architecture

```
Live Trading:
  Market Data → WebSocket → OrderBook → Strategy → OrderManager → Real Orders

Backtesting:
  JSONL File → DataLoader → OrderBook → Strategy → MockOrderManager → Simulated Orders
```

## Next Steps

1. Fix remaining OrderBook interface compatibility
2. Test end-to-end backtest with captured data
3. Add paper trading mode (live data, simulated orders)
4. Implement parameter optimization

