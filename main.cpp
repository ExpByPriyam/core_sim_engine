#include <iostream>
#include <vector>
#include <cmath>
#include <chrono>
#include <string>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

// ==========================================
// 1. CORE DATA STRUCTURES
// ==========================================
struct Tick {
    uint64_t timestamp; 
    double price;
    uint32_t volume;
    char side;          
    char padding[3];    
};

struct Trade {
    uint64_t timestamp;
    double price;
    int32_t quantity;   
};

// ==========================================
// 2. ZERO-COPY POSIX MMAP PARSER
// ==========================================
std::vector<Tick> LoadTicksFromCSV(const std::string& filepath) {
    std::vector<Tick> ticks;
    ticks.reserve(10'000'000); 

    int fd = open(filepath.c_str(), O_RDONLY);
    if (fd == -1) {
        std::cerr << "POSIX Error: Failed to open file descriptor.\n";
        return ticks;
    }

    struct stat sb;
    if (fstat(fd, &sb) == -1) {
        close(fd);
        std::cerr << "POSIX Error: Failed to fetch file stats.\n";
        return ticks;
    }
    size_t file_size = sb.st_size;

    char* file_data = static_cast<char*>(mmap(nullptr, file_size, PROT_READ, MAP_PRIVATE, fd, 0));
    if (file_data == MAP_FAILED) {
        close(fd);
        std::cerr << "POSIX Error: mmap allocation failed.\n";
        return ticks;
    }

    madvise(file_data, file_size, MADV_SEQUENTIAL);

    char* current = file_data;
    char* end = file_data + file_size;

    // Skip CSV header line
    while (current < end && *current != '\n') {
        current++;
    }
    current++; 

    while (current < end) {
        if (current >= end || *current == '\0') break;

        Tick t;
        
        // Parse Timestamp
        uint64_t ts = 0;
        while (current < end && *current != ',') {
            ts = ts * 10 + (*current - '0');
            current++;
        }
        t.timestamp = ts;
        current++; 

        // Parse Price
        double price = 0.0;
        while (current < end && *current != '.' && *current != ',') {
            price = price * 10.0 + (*current - '0');
            current++;
        }
        if (current < end && *current == '.') {
            current++;
            double factor = 0.1;
            while (current < end && *current != ',') {
                price += (*current - '0') * factor;
                factor *= 0.1;
                current++;
            }
        }
        t.price = price;
        current++; 

        // Parse Volume
        uint32_t vol = 0;
        while (current < end && *current != ',') {
            vol = vol * 10 + (*current - '0');
            current++;
        }
        t.volume = vol;
        current++; 

        // Parse Side
        t.side = *current;
        current++; 

        while (current < end && *current != '\n') {
            current++;
        }
        current++; 

        ticks.push_back(t);
    }

    munmap(file_data, file_size);
    close(fd);
    return ticks;
}

// ==========================================
// 3. THE SIMULATION ENGINE LOOP
// ==========================================
class BacktestEngine {
private:
    double cash;
    int32_t position;
    double equity;
    std::vector<double> equity_curve;
    std::vector<Trade> trade_log;

public:
    BacktestEngine(double initial_cash) 
        : cash(initial_cash), position(0), equity(initial_cash) {
        equity_curve.reserve(10'000'000); 
    }

    void Run(const std::vector<Tick>& market_data) {
        size_t total_ticks = market_data.size();
        for (size_t i = 0; i < total_ticks; ++i) {
            const Tick& tick = market_data[i];
            
            if (position == 0 && tick.side == 'S') { 
                ExecuteOrder(tick.timestamp, tick.price, 100); 
            } else if (position > 0 && tick.side == 'B') {
                ExecuteOrder(tick.timestamp, tick.price, -100); 
            }
            
            equity = cash + (position * tick.price);
            equity_curve.push_back(equity);
        }
    }

    const std::vector<double>& GetEquityCurve() const { return equity_curve; }

private:
    void ExecuteOrder(uint64_t ts, double price, int32_t qty) {
        cash -= (qty * price);
        position += qty;
        trade_log.push_back({ts, price, qty});
    }
};

// ==========================================
// 4. ANALYTICS CALCULATOR
// ==========================================
class RiskAnalytics {
public:
    static void ComputeMetrics(const std::vector<double>& equity_curve) {
        if (equity_curve.empty()) return;
        double peak = equity_curve[0];
        double max_drawdown = 0.0;
        
        std::vector<double> returns;
        returns.reserve(equity_curve.size());
        double sum_returns = 0.0;

        for (size_t i = 1; i < equity_curve.size(); ++i) {
            if (equity_curve[i] > peak) peak = equity_curve[i];
            double drawdown = (peak - equity_curve[i]) / peak;
            if (drawdown > max_drawdown) max_drawdown = drawdown;

            double ret = (equity_curve[i] - equity_curve[i-1]) / equity_curve[i-1];
            returns.push_back(ret);
            sum_returns += ret;
        }

        double mean_return = sum_returns / returns.size();
        double sum_sq_diff = 0.0;
        for (double r : returns) sum_sq_diff += (r - mean_return) * (r - mean_return);
        double std_dev = std::sqrt(sum_sq_diff / (returns.size() - 1));
        double sharpe = (std_dev == 0) ? 0.0 : (mean_return / std_dev); 

        std::cout << "\n=== SIMULATION RESULTS ===\n";
        std::cout << "Final Equity:   $" << equity_curve.back() << "\n";
        std::cout << "Max Drawdown:   " << (max_drawdown * 100.0) << "%\n";
        std::cout << "Raw Sharpe:     " << sharpe << "\n";
    }
};

// ==========================================
// 5. GLOBAL ENTRY POINT (THE LINKER TARGET)
// ==========================================
int main() {
    std::string data_path = "../data.csv"; 
    
    std::cout << "Loading data via POSIX mmap from " << data_path << "...\n";
    auto load_start = std::chrono::high_resolution_clock::now();
    
    std::vector<Tick> market_data = LoadTicksFromCSV(data_path);
    
    auto load_end = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double, std::milli> load_duration = load_end - load_start;
    
    std::cout << "Loaded " << market_data.size() << " ticks in " << load_duration.count() << " ms.\n";

    if (market_data.empty()) {
        std::cerr << "Error: No data parsed. Ensure you generated data.csv using the Python script.\n";
        return 1;
    }

    std::cout << "Running backtest simulation engine...\n";
    auto sim_start = std::chrono::high_resolution_clock::now();
    
    BacktestEngine engine(100000.0);
    engine.Run(market_data);
    
    auto sim_end = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double, std::milli> sim_duration = sim_end - sim_start;
    
    std::cout << "Simulation completed in " << sim_duration.count() << " ms.\n";
    RiskAnalytics::ComputeMetrics(engine.GetEquityCurve());

    return 0;
}