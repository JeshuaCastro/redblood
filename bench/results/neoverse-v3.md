With redis-benchmark:

| Workload | Server | Requests/s | p50 ms | p99 ms | p99.9 ms | vs Garnet |
| :-- | :-- | --: | --: | --: | --: | --: |
| GET, 1 client, no batching | Redblood | 62,914 | 0.015 | 0.023 | 0.039 | 1.45x |
| GET, 1 client, no batching | Redblood, no polling | 43,458 | 0.023 | 0.031 | 0.039 | 1.00x |
| GET, 1 client, no batching | Garnet | 43,371 | 0.023 | 0.055 | 0.063 | 1.00x |
| GET, 1 client, no batching | Garnet, free threads | 35,394 | 0.023 | 0.071 | 0.103 | 0.82x |
| GET, 1 client, no batching | Valkey | 39,840 | 0.023 | 0.031 | 0.047 | 0.92x |
| GET, 50 clients, no batching | Redblood | 255,301 | 0.095 | 0.167 | 0.319 | 1.46x |
| GET, 50 clients, no batching | Redblood, no polling | 232,255 | 0.095 | 0.191 | 0.319 | 1.33x |
| GET, 50 clients, no batching | Garnet | 174,162 | 0.143 | 0.423 | 2.423 | 1.00x |
| GET, 50 clients, no batching | Garnet, free threads | 174,301 | 0.135 | 1.159 | 3.199 | 1.00x |
| GET, 50 clients, no batching | Valkey | 174,249 | 0.239 | 0.287 | 1.583 | 1.00x |
| GET, 50 clients, batches of 16 | Redblood | 3,589,592 | 0.151 | 0.295 | 0.463 | 1.65x |
| GET, 50 clients, batches of 16 | Redblood, no polling | 3,420,593 | 0.151 | 0.239 | 0.423 | 1.57x |
| GET, 50 clients, batches of 16 | Garnet | 2,172,860 | 0.311 | 0.663 | 2.431 | 1.00x |
| GET, 50 clients, batches of 16 | Garnet, free threads | 1,772,658 | 0.239 | 1.975 | 3.391 | 0.82x |
| GET, 50 clients, batches of 16 | Valkey | 1,995,349 | 0.351 | 0.407 | 1.735 | 0.92x |
| GET, 50 clients, batches of 128 | Redblood | 12,770,206 | 0.375 | 0.727 | 1.407 | 2.61x |
| GET, 50 clients, batches of 128 | Redblood, no polling | 11,952,160 | 0.367 | 0.927 | 1.623 | 2.45x |
| GET, 50 clients, batches of 128 | Garnet | 3,873,966 | 1.415 | 1.783 | 3.295 | 0.79x |
| GET, 50 clients, batches of 128 | Garnet, free threads | 4,887,458 | 0.855 | 3.679 | 6.055 | 1.00x |
| GET, 50 clients, batches of 128 | Valkey | 3,253,976 | 1.783 | 1.959 | 3.047 | 0.67x |
| SET, 1 client, no batching | Redblood | 65,089 | 0.015 | 0.023 | 0.039 | 1.50x |
| SET, 1 client, no batching | Redblood, no polling | 43,371 | 0.023 | 0.031 | 0.039 | 1.00x |
| SET, 1 client, no batching | Garnet | 43,371 | 0.023 | 0.055 | 0.071 | 1.00x |
| SET, 1 client, no batching | Garnet, free threads | 35,394 | 0.023 | 0.071 | 0.079 | 0.82x |
| SET, 1 client, no batching | Valkey | 39,840 | 0.023 | 0.031 | 0.039 | 0.92x |
| SET, 50 clients, no batching | Redblood | 255,301 | 0.095 | 0.167 | 0.311 | 1.46x |
| SET, 50 clients, no batching | Redblood, no polling | 232,494 | 0.095 | 0.191 | 0.303 | 1.33x |
| SET, 50 clients, no batching | Garnet | 174,191 | 0.143 | 0.415 | 1.415 | 1.00x |
| SET, 50 clients, no batching | Garnet, free threads | 174,481 | 0.135 | 1.103 | 3.095 | 1.00x |
| SET, 50 clients, no batching | Valkey | 174,225 | 0.239 | 0.279 | 1.607 | 1.00x |
| SET, 50 clients, batches of 16 | Redblood | 3,421,732 | 0.151 | 0.295 | 0.455 | 1.62x |
| SET, 50 clients, batches of 16 | Redblood, no polling | 3,427,435 | 0.143 | 0.239 | 0.431 | 1.63x |
| SET, 50 clients, batches of 16 | Garnet | 2,107,486 | 0.335 | 0.527 | 2.215 | 1.00x |
| SET, 50 clients, batches of 16 | Garnet, free threads | 1,772,658 | 0.223 | 2.055 | 3.199 | 0.84x |
| SET, 50 clients, batches of 16 | Valkey | 1,868,833 | 0.359 | 0.407 | 1.567 | 0.89x |
| SET, 50 clients, batches of 128 | Redblood | 11,792,379 | 0.343 | 0.951 | 1.655 | 2.59x |
| SET, 50 clients, batches of 128 | Redblood, no polling | 11,960,131 | 0.335 | 0.895 | 1.527 | 2.62x |
| SET, 50 clients, batches of 128 | Garnet | 3,541,390 | 1.655 | 1.879 | 2.655 | 0.78x |
| SET, 50 clients, batches of 128 | Garnet, free threads | 4,558,415 | 0.975 | 4.383 | 8.007 | 1.00x |
| SET, 50 clients, batches of 128 | Valkey | 2,206,997 | 2.543 | 2.727 | 4.279 | 0.48x |

With client.c:

| Workload | Server | Requests/s | p50 ms | p99 ms | p99.9 ms | vs Garnet |
| :-- | :-- | --: | --: | --: | --: | --: |
| GET, 1 client, no batching | Redblood | 80,477 | 0.012 | 0.013 | 0.017 | 1.60x |
| GET, 1 client, no batching | Redblood, no polling | 53,543 | 0.018 | 0.021 | 0.025 | 1.06x |
| GET, 1 client, no batching | Garnet | 50,411 | 0.020 | 0.023 | 0.037 | 1.00x |
| GET, 1 client, no batching | Garnet, free threads | 43,842 | 0.020 | 0.064 | 0.074 | 0.87x |
| GET, 1 client, no batching | Valkey | 48,331 | 0.020 | 0.022 | 0.037 | 0.96x |
| GET, 2 clients, batches of 16 | Redblood | 1,574,308 | 0.019 | 0.026 | 0.036 | 1.38x |
| GET, 2 clients, batches of 16 | Redblood, no polling | 1,192,529 | 0.026 | 0.032 | 0.047 | 1.05x |
| GET, 2 clients, batches of 16 | Garnet | 1,137,531 | 0.026 | 0.052 | 0.076 | 1.00x |
| GET, 2 clients, batches of 16 | Garnet, free threads | 751,240 | 0.029 | 0.093 | 0.632 | 0.66x |
| GET, 2 clients, batches of 16 | Valkey | 1,021,830 | 0.030 | 0.033 | 0.057 | 0.90x |
| GET, 2 clients, batches of 64 | Redblood | 3,247,987 | 0.038 | 0.046 | 0.064 | 1.23x |
| GET, 2 clients, batches of 64 | Redblood, no polling | 2,787,443 | 0.044 | 0.055 | 0.076 | 1.06x |
| GET, 2 clients, batches of 64 | Garnet | 2,633,701 | 0.047 | 0.059 | 0.108 | 1.00x |
| GET, 2 clients, batches of 64 | Garnet, free threads | 2,153,454 | 0.046 | 0.123 | 0.726 | 0.82x |
| GET, 2 clients, batches of 64 | Valkey | 2,016,129 | 0.062 | 0.068 | 0.133 | 0.77x |
| GET, 2 clients, batches of 1024 | Redblood | 11,975,206 | 0.161 | 0.203 | 0.290 | 2.56x |
| GET, 2 clients, batches of 1024 | Redblood, no polling | 11,957,349 | 0.161 | 0.215 | 0.265 | 2.56x |
| GET, 2 clients, batches of 1024 | Garnet | 4,678,800 | 0.417 | 0.535 | 1.266 | 1.00x |
| GET, 2 clients, batches of 1024 | Garnet, free threads | 4,618,383 | 0.418 | 0.769 | 1.262 | 0.99x |
| GET, 2 clients, batches of 1024 | Valkey | 2,835,917 | 0.672 | 0.834 | 0.961 | 0.61x |
| GET, 2 clients, batches of 4096 | Redblood | 13,758,005 | 0.561 | 0.610 | 0.783 | 2.81x |
| GET, 2 clients, batches of 4096 | Redblood, no polling | 13,757,904 | 0.561 | 0.624 | 0.994 | 2.81x |
| GET, 2 clients, batches of 4096 | Garnet | 4,813,188 | 1.631 | 2.017 | 2.732 | 0.98x |
| GET, 2 clients, batches of 4096 | Garnet, free threads | 4,904,510 | 1.605 | 2.185 | 3.203 | 1.00x |
| GET, 2 clients, batches of 4096 | Valkey | 2,585,761 | 3.118 | 3.389 | 4.118 | 0.53x |
| SET, 1 client, no batching | Redblood | 79,032 | 0.012 | 0.014 | 0.017 | 1.69x |
| SET, 1 client, no batching | Redblood, no polling | 52,373 | 0.018 | 0.021 | 0.026 | 1.12x |
| SET, 1 client, no batching | Garnet | 46,673 | 0.021 | 0.025 | 0.057 | 1.00x |
| SET, 1 client, no batching | Garnet, free threads | 44,627 | 0.020 | 0.064 | 0.072 | 0.96x |
| SET, 1 client, no batching | Valkey | 47,504 | 0.020 | 0.023 | 0.036 | 1.02x |
| SET, 2 clients, batches of 64 | Redblood | 3,305,424 | 0.038 | 0.046 | 0.062 | 1.39x |
| SET, 2 clients, batches of 64 | Redblood, no polling | 2,820,112 | 0.044 | 0.054 | 0.074 | 1.19x |
| SET, 2 clients, batches of 64 | Garnet | 2,372,086 | 0.052 | 0.073 | 0.105 | 1.00x |
| SET, 2 clients, batches of 64 | Garnet, free threads | 1,804,489 | 0.066 | 0.116 | 0.703 | 0.76x |
| SET, 2 clients, batches of 64 | Valkey | 1,513,921 | 0.084 | 0.088 | 0.156 | 0.64x |
| SET, 2 clients, batches of 4096 | Redblood | 13,997,382 | 0.576 | 0.696 | 0.919 | 3.56x |
| SET, 2 clients, batches of 4096 | Redblood, no polling | 13,811,562 | 0.585 | 0.686 | 0.886 | 3.51x |
| SET, 2 clients, batches of 4096 | Garnet | 3,931,432 | 2.065 | 2.693 | 3.922 | 1.00x |
| SET, 2 clients, batches of 4096 | Garnet, free threads | 3,879,454 | 2.071 | 2.989 | 3.957 | 0.99x |
| SET, 2 clients, batches of 4096 | Valkey | 1,768,217 | 4.612 | 4.992 | 5.681 | 0.45x |

| Server | RSS empty | RSS with 1,000,000 keys of 64 B | Peak RSS |
| :-- | --: | --: | --: |
| Redblood | 4 MiB | 149 MiB | 290 MiB |
| Redblood, no polling | 4 MiB | 148 MiB | 290 MiB |
| Garnet | 76 MiB | 311 MiB | 426 MiB |
| Garnet, free threads | 76 MiB | 311 MiB | 432 MiB |
| Valkey | 8 MiB | 121 MiB | 234 MiB |
