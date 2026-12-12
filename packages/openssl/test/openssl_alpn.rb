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

# Calling read_nonblock (returning :wait_readable) on another SSLSocket inside
# alpn_select_cb must not leave stale TLS want-state on the completed handshake.
[false, true].each do |nonblock|
  other_srv = TCPServer.new("127.0.0.1", 0)
  other_port = other_srv.addr[1]
  other_sctx = server_ctx(nil)
  other_t = Thread.new do
    os = other_srv.accept
    ossl = OpenSSL::SSL::SSLSocket.new(os, other_sctx)
    ossl.accept
    [ossl, os]
  end
  other_cctx = OpenSSL::SSL::SSLContext.new
  other_cctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
  other_cs = TCPSocket.new("127.0.0.1", other_port)
  other_cssl = OpenSSL::SSL::SSLSocket.new(other_cs, other_cctx)
  other_cssl.connect
  other_ossl, other_os = other_t.value

  nb_probe = nil
  cb = lambda do |protos|
    nb_probe = other_cssl.read_nonblock(16, exception: false)
    protos.first
  end
  run_case("other_ssl_nb_#{nonblock}", ["h2", "http/1.1"], cb, nonblock)
  puts "other_ssl_nb_probe_#{nonblock}: #{nb_probe.inspect}"

  other_cssl.close
  other_cs.close
  other_ossl.close
  other_os.close
  other_srv.close
end

# Preserving explicit cause: nil (and default cause) for raises in alpn_select_cb.
[
  ["cb_rescue_cause_nil", false, lambda { |_p| begin; raise "inner"; rescue; raise OpenSSL::SSL::SSLError, "boom", cause: nil; end }],
  ["outer_rescue_cb_cause_nil", true, lambda { |_p| raise OpenSSL::SSL::SSLError, "boom", cause: nil }],
  ["outer_rescue_cb_default_cause", true, lambda { |_p| raise OpenSSL::SSL::SSLError, "boom" }]
].each do |label, outer_rescue, cb|
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  sctx = server_ctx(cb)
  t = Thread.new do
    sock = server.accept
    ssl = OpenSSL::SSL::SSLSocket.new(sock, sctx)
    begin
      if outer_rescue
        begin
          raise "outer_err"
        rescue => _outer
          ssl.accept
        end
      else
        ssl.accept
      end
      "ok"
    rescue => e
      c = e.cause
      "#{e.class}:#{e.message}:cause=#{c ? "#{c.class}:#{c.message}" : "nil"}"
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
  puts "#{label}: #{sres}"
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

# Driving a mid-handshake server socket (after accept_nonblock -> :wait_readable)
# via read_nonblock or write_nonblock must still deliver ALPN negotiation,
# callback exceptions, and non-local throw without leaking ALPN registrations.
def run_mid_io_case(label, op, cb)
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  ready = Queue.new
  sctx = server_ctx(cb)
  t = Thread.new do
    sock = server.accept
    ssl = OpenSSL::SSL::SSLSocket.new(sock, sctx)
    begin
      caught = catch(:abort) do
        r0 = ssl.accept_nonblock(exception: false)
        ready.push(r0 == :wait_readable)
        IO.select([sock])
        if op == :read_nb
          res = nil
          while true
            r = ssl.read_nonblock(16, exception: false)
            unless r == :wait_readable || r == :wait_writable
              res = "data:#{r.inspect}:#{ssl.alpn_protocol.inspect}"
              break
            end
            r == :wait_readable ? IO.select([sock]) : IO.select(nil, [sock])
          end
          res
        else
          res = nil
          while true
            r = ssl.write_nonblock("hi", exception: false)
            unless r == :wait_readable || r == :wait_writable
              res = "wrote:#{r}:#{ssl.alpn_protocol.inspect}"
              break
            end
            r == :wait_readable ? IO.select([sock]) : IO.select(nil, [sock])
          end
          res
        end
      end
      "ok:#{caught.inspect}"
    rescue => e
      "err:#{e.class}:#{e.message}"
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
  cctx.alpn_protocols = ["h2", "http/1.1"]
  csock = TCPSocket.new("127.0.0.1", port)
  ready.pop
  cssl = OpenSSL::SSL::SSLSocket.new(csock, cctx)
  begin
    cssl.connect
    cssl.write("hello") if op == :read_nb
    cssl.read(2) if op == :write_nb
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
  leaked_mid = defined?(OpenSSL::SSL::ALPN_SOCKETS) ? !OpenSSL::SSL::ALPN_SOCKETS.empty? : false
  puts "#{label}: server=#{sres} leaked=#{leaked_mid}"
end

run_mid_io_case("mid_read_nb_ok", :read_nb, lambda { |p| p.first })
run_mid_io_case("mid_write_nb_ok", :write_nb, lambda { |p| p.first })
run_mid_io_case("mid_read_nb_raise", :read_nb, lambda { |_p| raise ArgumentError, "bad_alpn" })
run_mid_io_case("mid_write_nb_raise", :write_nb, lambda { |_p| raise ArgumentError, "bad_alpn" })
run_mid_io_case("mid_read_nb_throw", :read_nb, lambda { |_p| throw :abort, :from_read_nb })
run_mid_io_case("mid_write_nb_throw", :write_nb, lambda { |_p| throw :abort, :from_write_nb })
