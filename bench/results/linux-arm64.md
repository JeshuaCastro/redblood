With redis-benchmark:

| Workload | Server | Requests/s | p50 ms | p99 ms | p99.9 ms | vs Garnet |
| :-- | :-- | --: | --: | --: | --: | --: |
| GET, 1 client, no batching | Redblood | 31,834 | 0.031 | 0.047 | 0.055 | 1.22x |
| GET, 1 client, no batching | Redblood, busy poll | 39,787 | 0.023 | 0.039 | 0.047 | 1.53x |
| GET, 1 client, no batching | Garnet | 26,025 | 0.039 | 0.087 | 0.119 | 1.00x |
| GET, 1 client, no batching | Garnet, free threads | 19,106 | 0.047 | 0.103 | 0.127 | 0.73x |
| GET, 1 client, no batching | Valkey | 28,932 | 0.031 | 0.047 | 0.119 | 1.11x |
| GET, 50 clients, no batching | Redblood | 198,962 | 0.119 | 0.327 | 0.623 | 2.03x |
| GET, 50 clients, no batching | Redblood, busy poll | 199,341 | 0.111 | 0.559 | 0.727 | 2.03x |
| GET, 50 clients, no batching | Garnet | 94,912 | 0.263 | 1.087 | 2.687 | 0.97x |
| GET, 50 clients, no batching | Garnet, free threads | 98,085 | 0.151 | 1.639 | 3.215 | 1.00x |
| GET, 50 clients, no batching | Valkey | 142,032 | 0.287 | 0.375 | 1.807 | 1.45x |
| GET, 50 clients, batches of 16 | Redblood | 2,180,302 | 0.311 | 0.591 | 1.159 | 1.82x |
| GET, 50 clients, batches of 16 | Redblood, busy poll | 2,177,467 | 0.303 | 0.639 | 1.183 | 1.82x |
| GET, 50 clients, batches of 16 | Garnet | 1,197,655 | 0.391 | 1.367 | 3.023 | 1.00x |
| GET, 50 clients, batches of 16 | Garnet, free threads | 1,195,139 | 0.343 | 2.303 | 3.671 | 1.00x |
| GET, 50 clients, batches of 16 | Valkey | 1,496,512 | 0.439 | 0.519 | 2.271 | 1.25x |
| GET, 50 clients, batches of 128 | Redblood | 3,421,297 | 1.543 | 3.175 | 3.567 | 0.97x |
| GET, 50 clients, batches of 128 | Redblood, busy poll | 3,588,436 | 1.583 | 3.223 | 3.503 | 1.02x |
| GET, 50 clients, batches of 128 | Garnet | 2,988,114 | 2.007 | 2.911 | 4.559 | 0.85x |
| GET, 50 clients, batches of 128 | Garnet, free threads | 3,533,950 | 1.247 | 4.663 | 7.591 | 1.00x |
| GET, 50 clients, batches of 128 | Valkey | 2,388,333 | 2.519 | 2.919 | 5.223 | 0.68x |
| SET, 1 client, no batching | Redblood | 31,570 | 0.031 | 0.047 | 0.055 | 1.29x |
| SET, 1 client, no batching | Redblood, busy poll | 43,443 | 0.023 | 0.031 | 0.047 | 1.77x |
| SET, 1 client, no batching | Garnet | 24,488 | 0.039 | 0.071 | 0.111 | 1.00x |
| SET, 1 client, no batching | Garnet, free threads | 19,098 | 0.047 | 0.103 | 0.119 | 0.78x |
| SET, 1 client, no batching | Valkey | 28,971 | 0.031 | 0.047 | 0.071 | 1.18x |
| SET, 50 clients, no batching | Redblood | 182,448 | 0.119 | 0.415 | 0.695 | 1.75x |
| SET, 50 clients, no batching | Redblood, busy poll | 199,227 | 0.111 | 0.607 | 0.759 | 1.91x |
| SET, 50 clients, no batching | Garnet | 95,801 | 0.255 | 0.831 | 2.655 | 0.92x |
| SET, 50 clients, no batching | Garnet, free threads | 104,272 | 0.143 | 1.439 | 3.183 | 1.00x |
| SET, 50 clients, no batching | Valkey | 141,922 | 0.295 | 0.383 | 2.103 | 1.36x |
| SET, 50 clients, batches of 16 | Redblood | 1,933,969 | 0.327 | 0.583 | 1.295 | 1.61x |
| SET, 50 clients, batches of 16 | Redblood, busy poll | 1,935,256 | 0.327 | 0.607 | 1.479 | 1.61x |
| SET, 50 clients, batches of 16 | Garnet | 1,199,120 | 0.367 | 1.103 | 2.751 | 1.00x |
| SET, 50 clients, batches of 16 | Garnet, free threads | 1,196,573 | 0.359 | 2.239 | 3.575 | 1.00x |
| SET, 50 clients, batches of 16 | Valkey | 1,450,958 | 0.471 | 0.599 | 2.215 | 1.21x |
| SET, 50 clients, batches of 128 | Redblood | 3,986,706 | 1.447 | 3.007 | 3.959 | 1.01x |
| SET, 50 clients, batches of 128 | Redblood, busy poll | 3,671,604 | 1.471 | 3.031 | 3.903 | 0.93x |
| SET, 50 clients, batches of 128 | Garnet | 3,153,060 | 1.919 | 2.847 | 3.943 | 0.80x |
| SET, 50 clients, batches of 128 | Garnet, free threads | 3,965,576 | 1.079 | 4.471 | 7.335 | 1.00x |
| SET, 50 clients, batches of 128 | Valkey | 1,580,029 | 3.615 | 3.967 | 5.879 | 0.40x |

With client.c:

| Workload | Server | Requests/s | p50 ms | p99 ms | p99.9 ms | vs Garnet |
| :-- | :-- | --: | --: | --: | --: | --: |
| GET, 1 client, no batching | Redblood | 37,732 | 0.026 | 0.031 | 0.044 | 1.21x |
| GET, 1 client, no batching | Redblood, busy poll | 55,649 | 0.017 | 0.021 | 0.027 | 1.79x |
| GET, 1 client, no batching | Garnet | 31,167 | 0.030 | 0.047 | 0.090 | 1.00x |
| GET, 1 client, no batching | Garnet, free threads | 24,093 | 0.039 | 0.086 | 0.108 | 0.77x |
| GET, 1 client, no batching | Valkey | 37,067 | 0.026 | 0.031 | 0.061 | 1.19x |
| GET, 2 clients, batches of 16 | Redblood | 833,544 | 0.037 | 0.050 | 0.080 | 1.17x |
| GET, 2 clients, batches of 16 | Redblood, busy poll | 1,108,755 | 0.027 | 0.039 | 0.074 | 1.56x |
| GET, 2 clients, batches of 16 | Garnet | 712,465 | 0.042 | 0.085 | 0.153 | 1.00x |
| GET, 2 clients, batches of 16 | Garnet, free threads | 533,283 | 0.051 | 0.131 | 0.505 | 0.75x |
| GET, 2 clients, batches of 16 | Valkey | 722,639 | 0.043 | 0.053 | 0.113 | 1.01x |
| GET, 2 clients, batches of 64 | Redblood | 1,959,479 | 0.063 | 0.085 | 0.123 | 1.18x |
| GET, 2 clients, batches of 64 | Redblood, busy poll | 2,364,269 | 0.051 | 0.072 | 0.127 | 1.42x |
| GET, 2 clients, batches of 64 | Garnet | 1,661,516 | 0.074 | 0.109 | 0.159 | 1.00x |
| GET, 2 clients, batches of 64 | Garnet, free threads | 1,409,398 | 0.079 | 0.166 | 0.881 | 0.85x |
| GET, 2 clients, batches of 64 | Valkey | 1,436,996 | 0.086 | 0.104 | 0.203 | 0.86x |
| GET, 2 clients, batches of 1024 | Redblood | 5,192,684 | 0.384 | 0.432 | 0.728 | 1.56x |
| GET, 2 clients, batches of 1024 | Redblood, busy poll | 5,081,750 | 0.390 | 0.469 | 0.797 | 1.53x |
| GET, 2 clients, batches of 1024 | Garnet | 3,323,862 | 0.600 | 0.750 | 1.435 | 1.00x |
| GET, 2 clients, batches of 1024 | Garnet, free threads | 3,106,314 | 0.636 | 0.982 | 1.680 | 0.93x |
| GET, 2 clients, batches of 1024 | Valkey | 1,978,086 | 0.951 | 1.202 | 1.691 | 0.60x |
| GET, 2 clients, batches of 4096 | Redblood | 5,487,983 | 1.448 | 1.736 | 2.211 | 1.56x |
| GET, 2 clients, batches of 4096 | Redblood, busy poll | 5,454,098 | 1.465 | 1.724 | 2.290 | 1.55x |
| GET, 2 clients, batches of 4096 | Garnet | 3,508,511 | 2.280 | 2.923 | 3.566 | 1.00x |
| GET, 2 clients, batches of 4096 | Garnet, free threads | 3,449,823 | 2.302 | 2.952 | 4.383 | 0.98x |
| GET, 2 clients, batches of 4096 | Valkey | 1,852,322 | 4.369 | 4.713 | 5.032 | 0.53x |
| SET, 1 client, no batching | Redblood | 38,378 | 0.025 | 0.031 | 0.041 | 1.22x |
| SET, 1 client, no batching | Redblood, busy poll | 56,403 | 0.017 | 0.021 | 0.027 | 1.79x |
| SET, 1 client, no batching | Garnet | 31,490 | 0.030 | 0.046 | 0.093 | 1.00x |
| SET, 1 client, no batching | Garnet, free threads | 24,100 | 0.039 | 0.084 | 0.111 | 0.77x |
| SET, 1 client, no batching | Valkey | 36,573 | 0.026 | 0.032 | 0.062 | 1.16x |
| SET, 2 clients, batches of 64 | Redblood | 2,016,760 | 0.062 | 0.084 | 0.122 | 1.16x |
| SET, 2 clients, batches of 64 | Redblood, busy poll | 2,450,465 | 0.050 | 0.069 | 0.149 | 1.41x |
| SET, 2 clients, batches of 64 | Garnet | 1,738,542 | 0.071 | 0.100 | 0.214 | 1.00x |
| SET, 2 clients, batches of 64 | Garnet, free threads | 1,403,097 | 0.081 | 0.172 | 0.921 | 0.81x |
| SET, 2 clients, batches of 64 | Valkey | 1,084,528 | 0.115 | 0.133 | 0.251 | 0.62x |
| SET, 2 clients, batches of 4096 | Redblood | 5,367,833 | 1.486 | 2.019 | 2.290 | 1.54x |
| SET, 2 clients, batches of 4096 | Redblood, busy poll | 5,251,411 | 1.510 | 2.055 | 2.336 | 1.51x |
| SET, 2 clients, batches of 4096 | Garnet | 3,483,012 | 2.331 | 2.997 | 4.247 | 1.00x |
| SET, 2 clients, batches of 4096 | Garnet, free threads | 3,326,222 | 2.396 | 3.730 | 4.662 | 0.95x |
| SET, 2 clients, batches of 4096 | Valkey | 1,270,959 | 6.401 | 6.906 | 7.537 | 0.36x |

| Server | RSS empty | RSS with 1,000,000 keys of 64 B | Peak RSS |
| :-- | --: | --: | --: |
| Redblood | 4 MiB | 148 MiB | 289 MiB |
| Redblood, busy poll | 4 MiB | 148 MiB | 288 MiB |
| Garnet | 76 MiB | 311 MiB | 432 MiB |
| Garnet, free threads | 76 MiB | 311 MiB | 429 MiB |
| Valkey | 8 MiB | 121 MiB | 234 MiB |
