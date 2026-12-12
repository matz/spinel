# spinel: not-cruby -- SSLSocket#sysclose during alpn_select_cb varies between OpenSSL 3.x and 4.x in CRuby; Spinel defers SSL_free and raises OpenSSL::SSL::SSLError
require "openssl"
require "socket"

LEAF_PEM = <<~PEM
-----BEGIN CERTIFICATE-----
MIIBdDCCARmgAwIBAgICFOUwCgYIKoZIzj0EAwIwHDEaMBgGA1UEAwwRSGFuIFJp
dmVyIFRlc3QgQ0EwIBcNMjYxMDE3MTMxNTUzWhgPMjEyNjA5MjMxMzE1NTNaMCMx
ITAfBgNVBAMMGHR1cm4uamF5YW5nLWRvbmcuZXhhbXBsZTBZMBMGByqGSM49AgEG
CCqGSM49AwEHA0IABLd+fb/6Dh7v0j8wTq9i9pMngYdBanyRG+Gx0hNVWGPdXG6v
lmzEDNShpSzBykTn2fdUaBUldnyOAWzdNprHF2CjQjBAMB0GA1UdDgQWBBRSzkcf
82FjWxf5FScoX08DsF8reTAfBgNVHSMEGDAWgBSjujTEcYqXXjx+n6wC/MwOL5VK
0TAKBggqhkjOPQQDAgNJADBGAiEA9iM/A6HVmXKQL7XDGgjN7f2wiWkZ6calAR65
i16rYbcCIQDjR0XO8BgjrG6mI7C5NevMDdYCuW4qRPD35tzRvssOYw==
-----END CERTIFICATE-----
PEM

KEY_PEM = <<~PEM
-----BEGIN EC PRIVATE KEY-----
MHcCAQEEIPIRlQfBz7+HavOzW8H69dntBcUZ0MicF3/FxGctM0W1oAoGCCqGSM49
AwEHoUQDQgAEt359v/oOHu/SPzBOr2L2kyeBh0FqfJEb4bHSE1VYY91cbq+WbMQM
1KGlLMHKROfZ91RoFSV2fI4BbN02mscXYA==
-----END EC PRIVATE KEY-----
PEM

LEAF = OpenSSL::X509::Certificate.new(LEAF_PEM)
KEY = OpenSSL::PKey.read(KEY_PEM)

# Closing the SSLSocket inside alpn_select_cb (both blocking accept and
# non-blocking accept_nonblock after :wait_readable) must not UAF the active
# SSL* or leak ALPN registrations.
[false, true].each do |nonblock|
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  ready = Queue.new
  sctx = OpenSSL::SSL::SSLContext.new
  sctx.cert = LEAF
  sctx.key = KEY
  ssl_ref = nil
  sctx.alpn_select_cb = lambda do |protos|
    ssl_ref.sysclose
    ssl_ref.sysclose
    protos.first
  end
  t = Thread.new do
    sock = server.accept
    ssl = OpenSSL::SSL::SSLSocket.new(sock, sctx)
    ssl_ref = ssl
    begin
      if nonblock
        r0 = ssl.accept_nonblock(exception: false)
        ready.push(r0 == :wait_readable)
        loop do
          break if r0 == ssl
          if r0 == :wait_readable
            IO.select([sock])
          else
            IO.select(nil, [sock])
          end
          r0 = ssl.accept_nonblock(exception: false)
        end
      else
        ready.push(true)
        ssl.accept
      end
      "ok"
    rescue => e
      "err:#{e.class}"
    ensure
      sock.close unless sock.closed?
    end
  end

  cctx = OpenSSL::SSL::SSLContext.new
  cctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
  cctx.alpn_protocols = ["h2", "http/1.1"]
  csock = TCPSocket.new("127.0.0.1", port)
  # Wait until server has entered accept_nonblock (returning :wait_readable
  # with @handle >= 0) before sending ClientHello.
  ready.pop
  cssl = OpenSSL::SSL::SSLSocket.new(csock, cctx)
  begin
    cssl.connect
  rescue => _e
  ensure
    begin
      cssl.close
    rescue => _e
    end
    csock.close unless csock.closed?
  end
  sres = t.value
  server.close
  leaked_cb = defined?(OpenSSL::SSL::ALPN_SOCKETS) ? !OpenSSL::SSL::ALPN_SOCKETS.empty? : false
  puts "sysclose_in_cb_nb=#{nonblock}: server=#{sres} leaked=#{leaked_cb}"
end

# Closing the SSLSocket inside alpn_select_cb reached through read_nonblock or
# write_nonblock (after accept_nonblock -> :wait_readable) must also defer
# SSL_free without UAF or leaking ALPN registrations.
[:read_nb, :write_nb].each do |op|
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  ready = Queue.new
  sctx = OpenSSL::SSL::SSLContext.new
  sctx.cert = LEAF
  sctx.key = KEY
  ssl_ref = nil
  sctx.alpn_select_cb = lambda do |protos|
    ssl_ref.sysclose
    ssl_ref.sysclose
    protos.first
  end
  t = Thread.new do
    sock = server.accept
    ssl = OpenSSL::SSL::SSLSocket.new(sock, sctx)
    ssl_ref = ssl
    begin
      r0 = ssl.accept_nonblock(exception: false)
      ready.push(r0 == :wait_readable)
      IO.select([sock])
      if op == :read_nb
        ssl.read_nonblock(16, exception: false)
      else
        ssl.write_nonblock("hi", exception: false)
      end
      "ok"
    rescue => e
      "err:#{e.class}"
    ensure
      sock.close unless sock.closed?
    end
  end

  cctx = OpenSSL::SSL::SSLContext.new
  cctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
  cctx.alpn_protocols = ["h2", "http/1.1"]
  csock = TCPSocket.new("127.0.0.1", port)
  ready.pop
  cssl = OpenSSL::SSL::SSLSocket.new(csock, cctx)
  begin
    cssl.connect
  rescue => _e
  ensure
    begin
      cssl.close
    rescue => _e
    end
    csock.close unless csock.closed?
  end
  sres = t.value
  server.close
  leaked_io = defined?(OpenSSL::SSL::ALPN_SOCKETS) ? !OpenSSL::SSL::ALPN_SOCKETS.empty? : false
  puts "sysclose_in_cb_#{op}: server=#{sres} leaked=#{leaked_io}"
end
