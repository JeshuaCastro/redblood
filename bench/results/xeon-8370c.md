With redis-benchmark:

| Workload | Server | Requests/s | p50 ms | p99 ms | p99.9 ms | vs Garnet |
| :-- | :-- | --: | --: | --: | --: | --: |
| GET, 1 client, no batching | Redblood | 47,633 | 0.023 | 0.039 | 0.055 | 1.65x |
| GET, 1 client, no batching | Redblood, no polling | 31,811 | 0.031 | 0.047 | 0.063 | 1.10x |
| GET, 1 client, no batching | Garnet | 28,806 | 0.031 | 0.055 | 0.079 | 1.00x |
| GET, 1 client, no batching | Garnet, free threads | 26,486 | 0.039 | 0.063 | 0.087 | 0.92x |
| GET, 1 client, no batching | Valkey | 26,489 | 0.031 | 0.055 | 0.143 | 0.92x |
| GET, 50 clients, no batching | Redblood | 173,982 | 0.135 | 0.303 | 0.423 | 1.50x |
| GET, 50 clients, no batching | Redblood, no polling | 142,770 | 0.159 | 0.343 | 0.607 | 1.23x |
| GET, 50 clients, no batching | Garnet | 114,480 | 0.215 | 0.695 | 3.207 | 0.99x |
| GET, 50 clients, no batching | Garnet, free threads | 115,995 | 0.199 | 1.199 | 3.191 | 1.00x |
| GET, 50 clients, no batching | Valkey | 106,477 | 0.383 | 0.471 | 2.319 | 0.92x |
| GET, 50 clients, batches of 16 | Redblood | 2,127,286 | 0.239 | 0.495 | 0.775 | 1.59x |
| GET, 50 clients, batches of 16 | Redblood, no polling | 2,173,714 | 0.239 | 0.487 | 0.783 | 1.63x |
| GET, 50 clients, batches of 16 | Garnet | 1,328,906 | 0.263 | 1.799 | 3.279 | 1.00x |
| GET, 50 clients, batches of 16 | Garnet, free threads | 1,334,463 | 0.271 | 1.895 | 3.495 | 1.00x |
| GET, 50 clients, batches of 16 | Valkey | 1,103,375 | 0.623 | 0.863 | 2.279 | 0.83x |
| GET, 50 clients, batches of 128 | Redblood | 5,449,314 | 0.855 | 1.671 | 2.703 | 1.38x |
| GET, 50 clients, batches of 128 | Redblood, no polling | 5,581,398 | 0.847 | 1.759 | 2.751 | 1.41x |
| GET, 50 clients, batches of 128 | Garnet | 3,539,830 | 1.687 | 3.071 | 4.039 | 0.89x |
| GET, 50 clients, batches of 128 | Garnet, free threads | 3,958,360 | 1.087 | 3.887 | 5.711 | 1.00x |
| GET, 50 clients, batches of 128 | Valkey | 1,446,265 | 3.895 | 5.223 | 5.647 | 0.37x |
| SET, 1 client, no batching | Redblood | 47,633 | 0.023 | 0.039 | 0.055 | 1.65x |
| SET, 1 client, no batching | Redblood, no polling | 31,798 | 0.031 | 0.055 | 0.063 | 1.10x |
| SET, 1 client, no batching | Garnet | 28,864 | 0.031 | 0.055 | 0.079 | 1.00x |
| SET, 1 client, no batching | Garnet, free threads | 26,486 | 0.031 | 0.071 | 0.095 | 0.92x |
| SET, 1 client, no batching | Valkey | 26,498 | 0.039 | 0.055 | 0.087 | 0.92x |
| SET, 50 clients, no batching | Redblood | 173,895 | 0.135 | 0.295 | 0.439 | 1.50x |
| SET, 50 clients, no batching | Redblood, no polling | 154,849 | 0.151 | 0.327 | 0.527 | 1.34x |
| SET, 50 clients, no batching | Garnet | 115,982 | 0.207 | 0.575 | 2.631 | 1.00x |
| SET, 50 clients, no batching | Garnet, free threads | 115,898 | 0.191 | 0.967 | 3.127 | 1.00x |
| SET, 50 clients, no batching | Valkey | 115,823 | 0.375 | 0.471 | 2.495 | 1.00x |
| SET, 50 clients, batches of 16 | Redblood | 2,125,166 | 0.239 | 0.495 | 0.863 | 1.47x |
| SET, 50 clients, batches of 16 | Redblood, no polling | 1,933,692 | 0.231 | 0.503 | 0.847 | 1.34x |
| SET, 50 clients, batches of 16 | Garnet | 1,447,289 | 0.263 | 0.887 | 2.743 | 1.00x |
| SET, 50 clients, batches of 16 | Garnet, free threads | 1,329,492 | 0.271 | 1.583 | 3.279 | 0.92x |
| SET, 50 clients, batches of 16 | Valkey | 795,171 | 0.847 | 1.111 | 2.447 | 0.55x |
| SET, 50 clients, batches of 128 | Redblood | 5,599,892 | 0.791 | 1.735 | 3.071 | 1.53x |
| SET, 50 clients, batches of 128 | Redblood, no polling | 5,325,776 | 0.799 | 1.815 | 2.951 | 1.45x |
| SET, 50 clients, batches of 128 | Garnet | 3,186,825 | 1.759 | 2.767 | 3.903 | 0.87x |
| SET, 50 clients, batches of 128 | Garnet, free threads | 3,670,840 | 1.143 | 3.823 | 4.999 | 1.00x |
| SET, 50 clients, batches of 128 | Valkey | 1,084,964 | 5.351 | 7.367 | 7.967 | 0.30x |

With client.c:

| Workload | Server | Requests/s | p50 ms | p99 ms | p99.9 ms | vs Garnet |
| :-- | :-- | --: | --: | --: | --: | --: |
| GET, 1 client, no batching | Redblood | 57,602 | 0.016 | 0.030 | 0.037 | 1.76x |
| GET, 1 client, no batching | Redblood, no polling | 36,862 | 0.025 | 0.041 | 0.054 | 1.12x |
| GET, 1 client, no batching | Garnet | 32,776 | 0.029 | 0.045 | 0.066 | 1.00x |
| GET, 1 client, no batching | Garnet, free threads | 32,269 | 0.029 | 0.068 | 0.088 | 0.98x |
| GET, 1 client, no batching | Valkey | 31,145 | 0.031 | 0.046 | 0.065 | 0.95x |
| GET, 2 clients, batches of 16 | Redblood | 1,115,390 | 0.026 | 0.042 | 0.058 | 1.27x |
| GET, 2 clients, batches of 16 | Redblood, no polling | 819,864 | 0.037 | 0.054 | 0.073 | 0.94x |
| GET, 2 clients, batches of 16 | Garnet | 875,805 | 0.035 | 0.055 | 0.158 | 1.00x |
| GET, 2 clients, batches of 16 | Garnet, free threads | 647,773 | 0.037 | 0.129 | 0.661 | 0.74x |
| GET, 2 clients, batches of 16 | Valkey | 553,224 | 0.055 | 0.075 | 0.147 | 0.63x |
| GET, 2 clients, batches of 64 | Redblood | 2,248,139 | 0.051 | 0.084 | 0.122 | 1.08x |
| GET, 2 clients, batches of 64 | Redblood, no polling | 2,119,223 | 0.058 | 0.084 | 0.110 | 1.02x |
| GET, 2 clients, batches of 64 | Garnet | 2,084,449 | 0.059 | 0.082 | 0.126 | 1.00x |
| GET, 2 clients, batches of 64 | Garnet, free threads | 1,738,455 | 0.061 | 0.147 | 0.508 | 0.83x |
| GET, 2 clients, batches of 64 | Valkey | 969,664 | 0.128 | 0.172 | 0.233 | 0.47x |
| GET, 2 clients, batches of 1024 | Redblood | 7,509,730 | 0.242 | 0.392 | 0.472 | 1.86x |
| GET, 2 clients, batches of 1024 | Redblood, no polling | 7,515,597 | 0.243 | 0.391 | 0.607 | 1.86x |
| GET, 2 clients, batches of 1024 | Garnet | 4,047,045 | 0.476 | 0.622 | 0.910 | 1.00x |
| GET, 2 clients, batches of 1024 | Garnet, free threads | 3,889,849 | 0.496 | 0.633 | 1.294 | 0.96x |
| GET, 2 clients, batches of 1024 | Valkey | 1,285,373 | 1.547 | 2.260 | 2.343 | 0.32x |
| GET, 2 clients, batches of 4096 | Redblood | 8,552,357 | 0.838 | 1.386 | 1.792 | 2.03x |
| GET, 2 clients, batches of 4096 | Redblood, no polling | 8,457,675 | 0.848 | 1.387 | 2.115 | 2.01x |
| GET, 2 clients, batches of 4096 | Garnet | 4,189,467 | 1.841 | 2.444 | 3.598 | 0.99x |
| GET, 2 clients, batches of 4096 | Garnet, free threads | 4,214,223 | 1.822 | 2.598 | 3.424 | 1.00x |
| GET, 2 clients, batches of 4096 | Valkey | 1,269,134 | 6.256 | 8.248 | 9.558 | 0.30x |
| SET, 1 client, no batching | Redblood | 56,536 | 0.016 | 0.031 | 0.038 | 1.72x |
| SET, 1 client, no batching | Redblood, no polling | 35,281 | 0.026 | 0.044 | 0.056 | 1.07x |
| SET, 1 client, no batching | Garnet | 32,060 | 0.030 | 0.048 | 0.083 | 0.97x |
| SET, 1 client, no batching | Garnet, free threads | 32,887 | 0.029 | 0.063 | 0.088 | 1.00x |
| SET, 1 client, no batching | Valkey | 30,049 | 0.032 | 0.048 | 0.068 | 0.91x |
| SET, 2 clients, batches of 64 | Redblood | 2,293,790 | 0.050 | 0.080 | 0.110 | 1.13x |
| SET, 2 clients, batches of 64 | Redblood, no polling | 2,106,963 | 0.059 | 0.087 | 0.112 | 1.04x |
| SET, 2 clients, batches of 64 | Garnet | 2,031,272 | 0.061 | 0.092 | 0.136 | 1.00x |
| SET, 2 clients, batches of 64 | Garnet, free threads | 1,773,423 | 0.064 | 0.134 | 0.693 | 0.87x |
| SET, 2 clients, batches of 64 | Valkey | 768,264 | 0.162 | 0.233 | 0.293 | 0.38x |
| SET, 2 clients, batches of 4096 | Redblood | 7,541,202 | 0.983 | 1.542 | 1.885 | 1.91x |
| SET, 2 clients, batches of 4096 | Redblood, no polling | 7,583,754 | 0.980 | 1.541 | 1.772 | 1.92x |
| SET, 2 clients, batches of 4096 | Garnet | 3,951,277 | 2.038 | 2.755 | 3.489 | 1.00x |
| SET, 2 clients, batches of 4096 | Garnet, free threads | 3,876,299 | 2.055 | 3.095 | 4.045 | 0.98x |
| SET, 2 clients, batches of 4096 | Valkey | 916,124 | 8.817 | 11.153 | 11.328 | 0.23x |

| Server | RSS empty | RSS with 1,000,000 keys of 64 B | Peak RSS |
| :-- | --: | --: | --: |
| Redblood | 4 MiB | 149 MiB | 291 MiB |
| Redblood, no polling | 4 MiB | 149 MiB | 290 MiB |
| Garnet | 74 MiB | 309 MiB | 424 MiB |
| Garnet, free threads | 75 MiB | 310 MiB | 429 MiB |
| Valkey | 9 MiB | 122 MiB | 235 MiB |
