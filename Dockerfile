# Runtime image for a ./redblood built beforehand on Ubuntu 24.04 (CI does this) with:
#   blood build redblood.main --opt 3 --lto full -o redblood
# The server has no TLS, so publish the port on a trusted network only, and pass --requirepass.
FROM ubuntu:24.04
WORKDIR /var/lib/redblood
COPY redblood /usr/local/bin/redblood
EXPOSE 6379
ENTRYPOINT ["/usr/local/bin/redblood"]
CMD ["--host", "0.0.0.0", "--port", "6379", "--workers", "auto"]
