# generate_data.py
import os

print("Generating mock market ticks...")

# Adjust this count to scale file size:
# 10,000,000 rows = ~450 MB (Great for a fast initial test)
# 100,000,000 rows = ~4.5 GB (The heavy-duty scale test)
TOTAL_TICKS = 10_000_000

filename = "data.csv"
base_price = 100.0

with open(filename, "w") as f:
    # Write the CSV Header
    f.write("timestamp,price,volume,side\n")

    for i in range(TOTAL_TICKS):
        # Slightly alter the price every tick to simulate random walk
        base_price += 0.01 if i % 2 == 0 else -0.01
        side = 'S' if i % 5 == 0 else 'B'

        # Format: timestamp, price, volume, side
        f.write(f"{1700000000000 + i},{base_price:.2f},10,{side}\n")

file_size_mb = os.path.getsize(filename) / (1024 * 1024)
print(f"Success! Created {filename} ({file_size_mb:.2f} MB)")
