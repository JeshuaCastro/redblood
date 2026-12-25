# Runtime image for a Linux build of ./redblood made beforehand with:
#   blood build redblood.main --opt 3 --lto full -o redblood
# This file has not been tested. The server has no TLS, so publish the port on a trusted network only,
# and pass --requirepass.
FROM debian:bookworm-slim
WORKDIR /var/lib/redblood
COPY redblood /usr/local/bin/redblood
EXPOSE 6379
ENTRYPOINT ["/usr/local/bin/redblood"]
CMD ["--host", "0.0.0.0", "--port", "6379", "--workers", "auto"]
