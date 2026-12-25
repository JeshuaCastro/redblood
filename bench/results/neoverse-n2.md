With redis-benchmark:

| Workload | Server | Requests/s | p50 ms | p99 ms | p99.9 ms | vs Garnet |
| :-- | :-- | --: | --: | --: | --: | --: |
| GET, 1 client, no batching | Redblood | 39,867 | 0.023 | 0.031 | 0.047 | 1.53x |
| GET, 1 client, no batching | Redblood, no polling | 31,834 | 0.031 | 0.039 | 0.055 | 1.22x |
| GET, 1 client, no batching | Garnet | 25,989 | 0.039 | 0.071 | 0.095 | 1.00x |
| GET, 1 client, no batching | Garnet, free threads | 19,098 | 0.047 | 0.103 | 0.119 | 0.73x |
| GET, 1 client, no batching | Valkey | 28,953 | 0.031 | 0.047 | 0.151 | 1.11x |
| GET, 50 clients, no batching | Redblood | 198,962 | 0.111 | 0.271 | 0.519 | 1.91x |
| GET, 50 clients, no batching | Redblood, no polling | 198,962 | 0.119 | 0.303 | 0.767 | 1.91x |
| GET, 50 clients, no batching | Garnet | 95,866 | 0.263 | 1.191 | 2.767 | 0.92x |
| GET, 50 clients, no batching | Garnet, free threads | 104,438 | 0.143 | 1.535 | 3.263 | 1.00x |
| GET, 50 clients, no batching | Valkey | 141,985 | 0.287 | 0.367 | 2.159 | 1.36x |
| GET, 50 clients, batches of 16 | Redblood | 2,493,510 | 0.207 | 0.503 | 0.943 | 2.15x |
| GET, 50 clients, batches of 16 | Redblood, no polling | 2,488,774 | 0.207 | 0.471 | 0.807 | 2.14x |
| GET, 50 clients, batches of 16 | Garnet | 1,161,007 | 0.375 | 1.383 | 2.855 | 1.00x |
| GET, 50 clients, batches of 16 | Garnet, free threads | 1,158,259 | 0.367 | 2.319 | 4.383 | 1.00x |
| GET, 50 clients, batches of 16 | Valkey | 1,497,261 | 0.439 | 0.519 | 2.319 | 1.29x |
| GET, 50 clients, batches of 128 | Redblood | 6,896,566 | 0.639 | 1.135 | 1.935 | 1.88x |
| GET, 50 clients, batches of 128 | Redblood, no polling | 7,944,348 | 0.655 | 1.191 | 2.095 | 2.16x |
| GET, 50 clients, batches of 128 | Garnet | 2,938,488 | 2.023 | 2.839 | 3.911 | 0.80x |
| GET, 50 clients, batches of 128 | Garnet, free threads | 3,674,766 | 1.255 | 4.647 | 7.631 | 1.00x |
| GET, 50 clients, batches of 128 | Valkey | 2,125,541 | 2.479 | 2.911 | 4.831 | 0.58x |
| SET, 1 client, no batching | Redblood | 40,118 | 0.023 | 0.031 | 0.047 | 1.51x |
| SET, 1 client, no batching | Redblood, no polling | 31,834 | 0.031 | 0.047 | 0.055 | 1.20x |
| SET, 1 client, no batching | Garnet | 26,516 | 0.039 | 0.071 | 0.103 | 1.00x |
| SET, 1 client, no batching | Garnet, free threads | 19,113 | 0.047 | 0.103 | 0.111 | 0.72x |
| SET, 1 client, no batching | Valkey | 31,539 | 0.031 | 0.047 | 0.071 | 1.19x |
| SET, 50 clients, no batching | Redblood | 199,299 | 0.111 | 0.279 | 0.567 | 1.91x |
| SET, 50 clients, no batching | Redblood, no polling | 183,662 | 0.119 | 0.351 | 0.671 | 1.76x |
| SET, 50 clients, no batching | Garnet | 94,783 | 0.255 | 0.767 | 2.343 | 0.91x |
| SET, 50 clients, no batching | Garnet, free threads | 104,390 | 0.135 | 1.223 | 3.207 | 1.00x |
| SET, 50 clients, no batching | Valkey | 142,174 | 0.287 | 0.351 | 2.111 | 1.36x |
| SET, 50 clients, batches of 16 | Redblood | 2,740,852 | 0.191 | 0.511 | 0.807 | 2.29x |
| SET, 50 clients, batches of 16 | Redblood, no polling | 2,735,648 | 0.191 | 0.479 | 0.919 | 2.29x |
| SET, 50 clients, batches of 16 | Garnet | 1,197,128 | 0.367 | 1.119 | 2.599 | 1.00x |
| SET, 50 clients, batches of 16 | Garnet, free threads | 1,196,649 | 0.359 | 2.167 | 3.495 | 1.00x |
| SET, 50 clients, batches of 16 | Valkey | 1,452,091 | 0.479 | 0.599 | 2.127 | 1.21x |
| SET, 50 clients, batches of 128 | Redblood | 7,391,360 | 0.599 | 1.423 | 2.511 | 1.91x |
| SET, 50 clients, batches of 128 | Redblood, no polling | 7,952,224 | 0.607 | 1.359 | 2.447 | 2.06x |
| SET, 50 clients, batches of 128 | Garnet | 2,895,163 | 1.959 | 2.823 | 4.127 | 0.75x |
| SET, 50 clients, batches of 128 | Garnet, free threads | 3,867,395 | 1.087 | 4.479 | 7.079 | 1.00x |
| SET, 50 clients, batches of 128 | Valkey | 1,592,407 | 3.671 | 3.871 | 5.239 | 0.41x |

With client.c:

| Workload | Server | Requests/s | p50 ms | p99 ms | p99.9 ms | vs Garnet |
| :-- | :-- | --: | --: | --: | --: | --: |
| GET, 1 client, no batching | Redblood | 53,991 | 0.018 | 0.022 | 0.026 | 1.74x |
| GET, 1 client, no batching | Redblood, no polling | 39,188 | 0.025 | 0.029 | 0.041 | 1.26x |
| GET, 1 client, no batching | Garnet | 31,081 | 0.030 | 0.064 | 0.089 | 1.00x |
| GET, 1 client, no batching | Garnet, free threads | 23,558 | 0.040 | 0.084 | 0.098 | 0.76x |
| GET, 1 client, no batching | Valkey | 38,033 | 0.025 | 0.030 | 0.062 | 1.22x |
| GET, 2 clients, batches of 16 | Redblood | 1,148,611 | 0.027 | 0.037 | 0.054 | 1.62x |
| GET, 2 clients, batches of 16 | Redblood, no polling | 861,775 | 0.036 | 0.049 | 0.078 | 1.21x |
| GET, 2 clients, batches of 16 | Garnet | 710,994 | 0.042 | 0.083 | 0.152 | 1.00x |
| GET, 2 clients, batches of 16 | Garnet, free threads | 549,009 | 0.048 | 0.128 | 0.462 | 0.77x |
| GET, 2 clients, batches of 16 | Valkey | 768,315 | 0.040 | 0.048 | 0.126 | 1.08x |
| GET, 2 clients, batches of 64 | Redblood | 2,338,273 | 0.050 | 0.076 | 0.115 | 1.35x |
| GET, 2 clients, batches of 64 | Redblood, no polling | 2,096,398 | 0.059 | 0.081 | 0.119 | 1.21x |
| GET, 2 clients, batches of 64 | Garnet | 1,730,252 | 0.072 | 0.098 | 0.341 | 1.00x |
| GET, 2 clients, batches of 64 | Garnet, free threads | 1,376,580 | 0.082 | 0.164 | 0.924 | 0.80x |
| GET, 2 clients, batches of 64 | Valkey | 1,466,135 | 0.084 | 0.098 | 0.226 | 0.85x |
| GET, 2 clients, batches of 1024 | Redblood | 7,517,899 | 0.259 | 0.421 | 0.486 | 2.28x |
| GET, 2 clients, batches of 1024 | Redblood, no polling | 7,498,383 | 0.261 | 0.327 | 0.465 | 2.27x |
| GET, 2 clients, batches of 1024 | Garnet | 3,296,461 | 0.604 | 0.723 | 1.338 | 1.00x |
| GET, 2 clients, batches of 1024 | Garnet, free threads | 3,174,568 | 0.623 | 0.909 | 1.317 | 0.96x |
| GET, 2 clients, batches of 1024 | Valkey | 2,060,666 | 0.934 | 1.169 | 1.716 | 0.63x |
| GET, 2 clients, batches of 4096 | Redblood | 9,153,687 | 0.857 | 0.991 | 1.245 | 2.57x |
| GET, 2 clients, batches of 4096 | Redblood, no polling | 9,043,929 | 0.866 | 1.021 | 1.812 | 2.54x |
| GET, 2 clients, batches of 4096 | Garnet | 3,564,869 | 2.228 | 2.796 | 3.598 | 1.00x |
| GET, 2 clients, batches of 4096 | Garnet, free threads | 3,554,113 | 2.242 | 2.928 | 4.193 | 1.00x |
| GET, 2 clients, batches of 4096 | Valkey | 1,888,208 | 4.289 | 4.683 | 5.067 | 0.53x |
| SET, 1 client, no batching | Redblood | 54,752 | 0.018 | 0.021 | 0.026 | 1.79x |
| SET, 1 client, no batching | Redblood, no polling | 38,856 | 0.025 | 0.030 | 0.040 | 1.27x |
| SET, 1 client, no batching | Garnet | 30,616 | 0.031 | 0.064 | 0.092 | 1.00x |
| SET, 1 client, no batching | Garnet, free threads | 24,008 | 0.039 | 0.085 | 0.095 | 0.78x |
| SET, 1 client, no batching | Valkey | 37,193 | 0.026 | 0.031 | 0.064 | 1.21x |
| SET, 2 clients, batches of 64 | Redblood | 2,447,443 | 0.048 | 0.075 | 0.123 | 1.39x |
| SET, 2 clients, batches of 64 | Redblood, no polling | 2,156,084 | 0.057 | 0.079 | 0.116 | 1.23x |
| SET, 2 clients, batches of 64 | Garnet | 1,758,567 | 0.071 | 0.104 | 0.219 | 1.00x |
| SET, 2 clients, batches of 64 | Garnet, free threads | 1,383,722 | 0.083 | 0.164 | 0.885 | 0.79x |
| SET, 2 clients, batches of 64 | Valkey | 1,128,040 | 0.111 | 0.123 | 0.287 | 0.64x |
| SET, 2 clients, batches of 4096 | Redblood | 8,251,521 | 0.972 | 1.266 | 1.730 | 2.36x |
| SET, 2 clients, batches of 4096 | Redblood, no polling | 8,403,830 | 0.959 | 1.223 | 1.627 | 2.40x |
| SET, 2 clients, batches of 4096 | Garnet | 3,494,974 | 2.308 | 2.980 | 4.426 | 1.00x |
| SET, 2 clients, batches of 4096 | Garnet, free threads | 3,428,226 | 2.340 | 3.705 | 4.483 | 0.98x |
| SET, 2 clients, batches of 4096 | Valkey | 1,288,646 | 6.323 | 6.782 | 7.360 | 0.37x |

| Server | RSS empty | RSS with 1,000,000 keys of 64 B | Peak RSS |
| :-- | --: | --: | --: |
| Redblood | 4 MiB | 149 MiB | 291 MiB |
| Redblood, no polling | 4 MiB | 148 MiB | 290 MiB |
| Garnet | 76 MiB | 311 MiB | 427 MiB |
| Garnet, free threads | 76 MiB | 311 MiB | 436 MiB |
| Valkey | 8 MiB | 121 MiB | 234 MiB |
