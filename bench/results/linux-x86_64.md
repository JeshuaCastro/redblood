With redis-benchmark:

| Workload | Server | Requests/s | p50 ms | p99 ms | p99.9 ms | vs Garnet |
| :-- | :-- | --: | --: | --: | --: | --: |
| GET, 1 client, no batching | Redblood | 21,684 | 0.039 | 0.071 | 0.079 | 1.25x |
| GET, 1 client, no batching | Redblood, busy poll | 35,311 | 0.023 | 0.047 | 0.071 | 2.04x |
| GET, 1 client, no batching | Garnet | 16,010 | 0.047 | 0.095 | 0.135 | 0.93x |
| GET, 1 client, no batching | Garnet, free threads | 17,279 | 0.047 | 0.095 | 0.127 | 1.00x |
| GET, 1 client, no batching | Valkey | 18,324 | 0.047 | 0.079 | 0.175 | 1.06x |
| GET, 50 clients, no batching | Redblood | 85,601 | 0.255 | 0.599 | 0.911 | 1.12x |
| GET, 50 clients, no batching | Redblood, busy poll | 104,355 | 0.215 | 0.559 | 0.967 | 1.36x |
| GET, 50 clients, no batching | Garnet | 69,665 | 0.319 | 1.047 | 2.391 | 0.91x |
| GET, 50 clients, no batching | Garnet, free threads | 76,539 | 0.319 | 1.319 | 2.879 | 1.00x |
| GET, 50 clients, no batching | Valkey | 75,993 | 0.567 | 1.303 | 2.967 | 0.99x |
| GET, 50 clients, batches of 16 | Redblood | 1,378,937 | 0.295 | 0.743 | 1.087 | 1.39x |
| GET, 50 clients, batches of 16 | Redblood, busy poll | 1,328,608 | 0.287 | 0.951 | 1.175 | 1.34x |
| GET, 50 clients, batches of 16 | Garnet | 991,389 | 0.383 | 1.407 | 2.375 | 1.00x |
| GET, 50 clients, batches of 16 | Garnet, free threads | 956,431 | 0.391 | 1.823 | 3.439 | 0.96x |
| GET, 50 clients, batches of 16 | Valkey | 870,822 | 0.751 | 1.863 | 3.311 | 0.88x |
| GET, 50 clients, batches of 128 | Redblood | 3,166,533 | 1.775 | 3.679 | 4.175 | 0.89x |
| GET, 50 clients, batches of 128 | Redblood, busy poll | 3,149,958 | 1.759 | 3.639 | 4.007 | 0.88x |
| GET, 50 clients, batches of 128 | Garnet | 2,986,126 | 1.895 | 3.567 | 4.695 | 0.84x |
| GET, 50 clients, batches of 128 | Garnet, free threads | 3,564,649 | 1.143 | 3.943 | 5.735 | 1.00x |
| GET, 50 clients, batches of 128 | Valkey | 1,593,244 | 3.535 | 4.879 | 6.087 | 0.45x |
| SET, 1 client, no batching | Redblood | 21,692 | 0.039 | 0.071 | 0.079 | 1.25x |
| SET, 1 client, no batching | Redblood, busy poll | 35,311 | 0.023 | 0.047 | 0.063 | 2.04x |
| SET, 1 client, no batching | Garnet | 17,334 | 0.047 | 0.087 | 0.119 | 1.00x |
| SET, 1 client, no batching | Garnet, free threads | 15,912 | 0.047 | 0.087 | 0.119 | 0.92x |
| SET, 1 client, no batching | Valkey | 19,056 | 0.047 | 0.079 | 0.143 | 1.10x |
| SET, 50 clients, no batching | Redblood | 85,575 | 0.263 | 0.631 | 1.007 | 1.12x |
| SET, 50 clients, no batching | Redblood, busy poll | 104,355 | 0.215 | 0.535 | 0.895 | 1.36x |
| SET, 50 clients, no batching | Garnet | 75,857 | 0.311 | 0.703 | 2.335 | 0.99x |
| SET, 50 clients, no batching | Garnet, free threads | 76,508 | 0.319 | 1.287 | 2.791 | 1.00x |
| SET, 50 clients, no batching | Valkey | 75,940 | 0.575 | 1.287 | 2.951 | 0.99x |
| SET, 50 clients, batches of 16 | Redblood | 1,329,492 | 0.295 | 0.783 | 1.303 | 1.27x |
| SET, 50 clients, batches of 16 | Redblood, busy poll | 1,331,320 | 0.287 | 1.023 | 1.439 | 1.28x |
| SET, 50 clients, batches of 16 | Garnet | 956,496 | 0.383 | 1.279 | 2.039 | 0.92x |
| SET, 50 clients, batches of 16 | Garnet, free threads | 1,044,157 | 0.391 | 1.575 | 3.311 | 1.00x |
| SET, 50 clients, batches of 16 | Valkey | 733,996 | 0.879 | 1.631 | 3.271 | 0.70x |
| SET, 50 clients, batches of 128 | Redblood | 3,256,836 | 1.671 | 3.455 | 4.295 | 0.93x |
| SET, 50 clients, batches of 128 | Redblood, busy poll | 3,191,088 | 1.671 | 3.423 | 3.983 | 0.91x |
| SET, 50 clients, batches of 128 | Garnet | 2,902,062 | 1.879 | 3.351 | 4.607 | 0.83x |
| SET, 50 clients, batches of 128 | Garnet, free threads | 3,512,880 | 1.119 | 3.951 | 5.431 | 1.00x |
| SET, 50 clients, batches of 128 | Valkey | 1,236,723 | 4.927 | 7.543 | 8.079 | 0.35x |

With client.c:

| Workload | Server | Requests/s | p50 ms | p99 ms | p99.9 ms | vs Garnet |
| :-- | :-- | --: | --: | --: | --: | --: |
| GET, 1 client, no batching | Redblood | 28,558 | 0.032 | 0.056 | 0.068 | 1.31x |
| GET, 1 client, no batching | Redblood, busy poll | 46,049 | 0.020 | 0.036 | 0.048 | 2.10x |
| GET, 1 client, no batching | Garnet | 21,878 | 0.044 | 0.066 | 0.098 | 1.00x |
| GET, 1 client, no batching | Garnet, free threads | 21,525 | 0.045 | 0.071 | 0.096 | 0.98x |
| GET, 1 client, no batching | Valkey | 23,934 | 0.040 | 0.062 | 0.086 | 1.09x |
| GET, 2 clients, batches of 16 | Redblood | 577,277 | 0.054 | 0.077 | 0.104 | 0.97x |
| GET, 2 clients, batches of 16 | Redblood, busy poll | 819,980 | 0.039 | 0.058 | 0.082 | 1.38x |
| GET, 2 clients, batches of 16 | Garnet | 593,385 | 0.051 | 0.086 | 0.152 | 1.00x |
| GET, 2 clients, batches of 16 | Garnet, free threads | 540,320 | 0.053 | 0.118 | 0.388 | 0.91x |
| GET, 2 clients, batches of 16 | Valkey | 499,674 | 0.061 | 0.086 | 0.143 | 0.84x |
| GET, 2 clients, batches of 64 | Redblood | 1,584,003 | 0.078 | 0.111 | 0.152 | 1.00x |
| GET, 2 clients, batches of 64 | Redblood, busy poll | 1,940,231 | 0.063 | 0.087 | 0.148 | 1.22x |
| GET, 2 clients, batches of 64 | Garnet | 1,587,861 | 0.076 | 0.122 | 0.202 | 1.00x |
| GET, 2 clients, batches of 64 | Garnet, free threads | 1,472,942 | 0.080 | 0.151 | 0.653 | 0.93x |
| GET, 2 clients, batches of 64 | Valkey | 986,211 | 0.123 | 0.174 | 0.259 | 0.62x |
| GET, 2 clients, batches of 1024 | Redblood | 4,892,883 | 0.394 | 0.542 | 0.816 | 1.33x |
| GET, 2 clients, batches of 1024 | Redblood, busy poll | 4,872,129 | 0.392 | 0.541 | 0.880 | 1.33x |
| GET, 2 clients, batches of 1024 | Garnet | 3,666,879 | 0.535 | 0.651 | 1.143 | 1.00x |
| GET, 2 clients, batches of 1024 | Garnet, free threads | 3,586,046 | 0.552 | 0.655 | 1.130 | 0.98x |
| GET, 2 clients, batches of 1024 | Valkey | 1,585,350 | 1.170 | 2.025 | 2.293 | 0.43x |
| GET, 2 clients, batches of 4096 | Redblood | 4,849,058 | 1.581 | 2.206 | 2.693 | 1.22x |
| GET, 2 clients, batches of 4096 | Redblood, busy poll | 4,874,493 | 1.576 | 2.207 | 2.632 | 1.23x |
| GET, 2 clients, batches of 4096 | Garnet | 3,961,269 | 1.990 | 2.603 | 3.368 | 1.00x |
| GET, 2 clients, batches of 4096 | Garnet, free threads | 3,953,897 | 2.002 | 2.729 | 4.103 | 1.00x |
| GET, 2 clients, batches of 4096 | Valkey | 1,466,083 | 5.423 | 7.119 | 8.786 | 0.37x |
| SET, 1 client, no batching | Redblood | 27,088 | 0.033 | 0.059 | 0.070 | 1.24x |
| SET, 1 client, no batching | Redblood, busy poll | 45,808 | 0.020 | 0.037 | 0.048 | 2.10x |
| SET, 1 client, no batching | Garnet | 21,779 | 0.044 | 0.067 | 0.096 | 1.00x |
| SET, 1 client, no batching | Garnet, free threads | 21,422 | 0.045 | 0.073 | 0.101 | 0.98x |
| SET, 1 client, no batching | Valkey | 23,152 | 0.041 | 0.065 | 0.092 | 1.06x |
| SET, 2 clients, batches of 64 | Redblood | 1,579,302 | 0.079 | 0.113 | 0.151 | 1.03x |
| SET, 2 clients, batches of 64 | Redblood, busy poll | 1,984,473 | 0.062 | 0.087 | 0.151 | 1.30x |
| SET, 2 clients, batches of 64 | Garnet | 1,528,606 | 0.079 | 0.129 | 0.321 | 1.00x |
| SET, 2 clients, batches of 64 | Garnet, free threads | 1,414,192 | 0.085 | 0.150 | 0.547 | 0.93x |
| SET, 2 clients, batches of 64 | Valkey | 781,226 | 0.157 | 0.238 | 0.270 | 0.51x |
| SET, 2 clients, batches of 4096 | Redblood | 3,952,235 | 2.102 | 2.499 | 2.688 | 1.05x |
| SET, 2 clients, batches of 4096 | Redblood, busy poll | 3,917,211 | 2.131 | 2.507 | 2.853 | 1.04x |
| SET, 2 clients, batches of 4096 | Garnet | 3,765,983 | 2.136 | 3.034 | 3.987 | 1.00x |
| SET, 2 clients, batches of 4096 | Garnet, free threads | 3,709,719 | 2.153 | 3.321 | 4.162 | 0.99x |
| SET, 2 clients, batches of 4096 | Valkey | 997,006 | 8.012 | 11.872 | 13.243 | 0.26x |

| Server | RSS empty | RSS with 1,000,000 keys of 64 B | Peak RSS |
| :-- | --: | --: | --: |
| Redblood | 4 MiB | 149 MiB | 289 MiB |
| Redblood, busy poll | 4 MiB | 149 MiB | 289 MiB |
| Garnet | 74 MiB | 309 MiB | 434 MiB |
| Garnet, free threads | 74 MiB | 309 MiB | 430 MiB |
| Valkey | 9 MiB | 122 MiB | 235 MiB |
