# ALPN negotiation on SSLContext and SSLSocket: client-advertised
# alpn_protocols, server alpn_select_cb, and SSLSocket#alpn_protocol on
# both blocking and non-blocking handshakes, plus mismatch/error paths.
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

def server_ctx(cb)
  ctx = OpenSSL::SSL::SSLContext.new
  ctx.cert = LEAF
  ctx.key = KEY
  ctx.alpn_select_cb = cb if cb
  ctx
end

def run_case(label, client_protos, cb, nonblock)
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  sctx = server_ctx(cb)
  t = Thread.new do
    sock = server.accept
    ssl = OpenSSL::SSL::SSLSocket.new(sock, sctx)
    begin
      if nonblock
        loop do
          r = ssl.accept_nonblock(exception: false)
          break if r == ssl
          if r == :wait_readable
            IO.select([sock])
          else
            IO.select(nil, [sock])
          end
        end
      else
        ssl.accept
      end
      proto = ssl.alpn_protocol
      line = ssl.gets
      ssl.write("ok:#{proto}:#{line}")
      ssl.close
      "ok:#{proto.inspect}"
    rescue => e
      "err:#{e.class}"
    ensure
      sock.close
    end
  end

  cctx = OpenSSL::SSL::SSLContext.new
  cctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
  cctx.alpn_protocols = client_protos unless client_protos.nil?
  sock = TCPSocket.new("127.0.0.1", port)
  ssl = OpenSSL::SSL::SSLSocket.new(sock, cctx)
  client_res = begin
    if nonblock
      loop do
        r = ssl.connect_nonblock(exception: false)
        break if r == ssl
        if r == :wait_readable
          IO.select([sock])
        else
          IO.select(nil, [sock])
        end
      end
    else
      ssl.connect
    end
    proto = ssl.alpn_protocol
    ssl.write("ping\n")
    reply = ssl.gets
    ssl.close
    "ok:#{proto.inspect}:#{reply ? reply.chomp : "eof"}"
  rescue => e
    "err:#{e.class}"
  ensure
    sock.close
  end
  server_res = t.value
  server.close
  puts "#{label}: server=#{server_res} client=#{client_res}"
end

# Defaults before handshake.
c0 = OpenSSL::SSL::SSLContext.new
p [c0.alpn_protocols.nil?, c0.alpn_select_cb.nil?]

# Negotiate h2 (blocking and non-blocking).
offered = []
pick = lambda do |protos|
  offered << protos
  protos.include?("h2") ? "h2" : protos.first
end
run_case("match_h2_block", ["h2", "http/1.1"], pick, false)
run_case("match_h2_nonblock", ["h2", "http/1.1"], pick, true)
run_case("match_h1", ["http/1.1"], pick, false)
p offered

# Callback returning nil, empty string, or raising SSLError.
run_case("cb_nil", ["h2"], lambda { |_p| nil }, false)
run_case("cb_empty", ["h2"], lambda { |_p| "" }, false)
run_case("cb_raise", ["h2"], lambda { |_p| raise OpenSSL::SSL::SSLError, "no match" }, false)
run_case("cb_raise_nb", ["h2"], lambda { |_p| raise OpenSSL::SSL::SSLError, "no match" }, true)

# No client ALPN extension: callback is not invoked, both sides see nil.
called = false
run_case("no_client_alpn", nil, lambda { |_p| called = true; "h2" }, false)
puts "no_client_alpn_called=#{called}"

# No server callback: handshake succeeds, both sides see nil.
run_case("no_server_cb", ["h2", "http/1.1"], nil, false)

# Invalid advertised protocol lengths raise SSLError on connect.
["", "a" * 256].each do |bad|
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  t = Thread.new { s = server.accept; s.close }
  cctx = OpenSSL::SSL::SSLContext.new
  cctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
  cctx.alpn_protocols = [bad]
  sock = TCPSocket.new("127.0.0.1", port)
  begin
    ssl = OpenSSL::SSL::SSLSocket.new(sock, cctx)
    ssl.connect
    puts "bad_len_#{bad.bytesize}: ok"
  rescue => e
    puts "bad_len_#{bad.bytesize}: #{e.class}"
  ensure
    sock.close
    t.join
    server.close
  end
end

# Non-ASCII UTF-8 protocol name of 128 bytes (length byte 0x80).
utf8_proto = "\u00e9" * 64
[
  ["utf8_pick_offered", lambda { |p| p.first }],
  ["utf8_pick_utf8", lambda { |_p| utf8_proto }]
].each do |label, cb|
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  sctx = server_ctx(cb)
  t = Thread.new do
    sock = server.accept
    ssl = OpenSSL::SSL::SSLSocket.new(sock, sctx)
    begin
      ssl.accept
      proto = ssl.alpn_protocol
      [proto.bytesize, proto.encoding == Encoding::BINARY, proto.b == utf8_proto.b]
    ensure
      ssl.close
      sock.close
    end
  end
  cctx = OpenSSL::SSL::SSLContext.new
  cctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
  cctx.alpn_protocols = [utf8_proto]
  sock = TCPSocket.new("127.0.0.1", port)
  ssl = OpenSSL::SSL::SSLSocket.new(sock, cctx)
  client_res = begin
    ssl.connect
    proto = ssl.alpn_protocol
    [proto.bytesize, proto.encoding == Encoding::BINARY, proto.b == utf8_proto.b]
  ensure
    ssl.close
    sock.close
  end
  server_res = t.value
  server.close
  puts "#{label}: server=#{server_res.inspect} client=#{client_res.inspect}"
end

# Retrying accept / accept_nonblock on a closed IO raises IOError and leaves
# no ALPN registration behind.
a, b = UNIXSocket.pair
sctx = server_ctx(lambda { |p| p.first })
ssl = OpenSSL::SSL::SSLSocket.new(a, sctx)
a.close
b.close
errs = []
3.times do
  begin
    ssl.accept_nonblock(exception: false)
  rescue IOError => e
    errs << e.class
  end
end
begin
  ssl.accept
rescue IOError => e
  errs << e.class
end
leaked = defined?(OpenSSL::SSL::ALPN_SOCKETS) ? !OpenSSL::SSL::ALPN_SOCKETS.empty? : false
puts "closed_accept: #{errs.inspect} leaked=#{leaked}"

# Closing the SSLSocket inside alpn_select_cb (both blocking accept and
# non-blocking accept_nonblock after :wait_readable) must not UAF the active
# SSL* or leak ALPN registrations.
[false, true].each do |nonblock|
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  ready = Queue.new
  sctx = server_ctx(nil)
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

# Non-local throw inside alpn_select_cb (blocking accept and post-:wait_readable
# accept_nonblock) must unwind cleanly without crossing OpenSSL C frames or
# leaking SSL slots / ALPN registrations.
[false, true].each do |nonblock|
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  ready = Queue.new
  sctx = server_ctx(lambda { |_p| throw :abort, :aborted })
  t = Thread.new do
    sock = server.accept
    ssl = OpenSSL::SSL::SSLSocket.new(sock, sctx)
    begin
      caught = catch(:abort) do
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
        :ok
      end
      "caught:#{caught.inspect}"
    ensure
      begin
        ssl.close
      rescue => _e
      end
      sock.close unless sock.closed?
    end
  end

  cctx = OpenSSL::SSL::SSLContext.new
  cctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
  cctx.alpn_protocols = ["h2"]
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
  leaked_throw = defined?(OpenSSL::SSL::ALPN_SOCKETS) ? !OpenSSL::SSL::ALPN_SOCKETS.empty? : false
  puts "throw_in_cb_nb=#{nonblock}: server=#{sres} leaked=#{leaked_throw}"
end
