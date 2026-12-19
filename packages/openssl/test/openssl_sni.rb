# Server-side SNI selection via SSLContext#servername_cb=: switching SSLContext
# on blocking and non-blocking handshakes, keeping the default context, missing
# SNI, SNI + ALPN interaction, invalid returns, raises, non-local throw, and
# mid-handshake read_nonblock / write_nonblock driving.
require "openssl"
require "socket"

DEFAULT_CERT_PEM = <<~PEM
-----BEGIN CERTIFICATE-----
MIIBITCByaADAgECAgEBMAoGCCqGSM49BAMCMBoxGDAWBgNVBAMMD2RlZmF1bHQu
ZXhhbXBsZTAgFw0yNjAxMDEwMDAwMDBaGA8yMTI2MDEwMTAwMDAwMFowGjEYMBYG
A1UEAwwPZGVmYXVsdC5leGFtcGxlMFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAE
rbmAJr3Y8xcfgcyoUFmjKkWcTeN+Px8bhI5D497U+3/oS/+TA8XQQZ/UL+DTH6c8
+IxHhSEd9zEYAnuXfJ2YojAKBggqhkjOPQQDAgNHADBEAiA71RI8YJj34fypg2qu
suM9jcObFS40RKNn9kSHUsCOCgIgEzbyPe3QPyeEu+G5k3n5GYvm3OjIPnOK41HF
UjBf3g8=
-----END CERTIFICATE-----
PEM

DEFAULT_KEY_PEM = <<~PEM
-----BEGIN EC PRIVATE KEY-----
MHcCAQEEIC4AeYfNujUYKy7m00QNil+gRI9dJ5Xv7vA1HPfdO61YoAoGCCqGSM49
AwEHoUQDQgAErbmAJr3Y8xcfgcyoUFmjKkWcTeN+Px8bhI5D497U+3/oS/+TA8XQ
QZ/UL+DTH6c8+IxHhSEd9zEYAnuXfJ2Yog==
-----END EC PRIVATE KEY-----
PEM

ALT_CERT_PEM = <<~PEM
-----BEGIN CERTIFICATE-----
MIIBGjCBwaADAgECAgECMAoGCCqGSM49BAMCMBYxFDASBgNVBAMMC2FsdC5leGFt
cGxlMCAXDTI2MDEwMTAwMDAwMFoYDzIxMjYwMTAxMDAwMDAwWjAWMRQwEgYDVQQD
DAthbHQuZXhhbXBsZTBZMBMGByqGSM49AgEGCCqGSM49AwEHA0IABB4BeRUMq5CI
DyM9CQYE5FJkhZEwLRNMjsJJ1NczdxClcn5mGzcewIwne+oZD2BRL2YKXTSBLXdD
76hhBADrLOswCgYIKoZIzj0EAwIDSAAwRQIhAK7tJwAbc0IM+xeX0e31ESuzwxch
9bRWEwBobPnpp2rPAiA67H8uItaeVLoz46kFFbUNKslQO8/7nUDuihd6ZEx+uw==
-----END CERTIFICATE-----
PEM

ALT_KEY_PEM = <<~PEM
-----BEGIN EC PRIVATE KEY-----
MHcCAQEEILPIHnPsg0xDVXo7pd9MvEvnpINxMwcYB/lPgmEZuEc7oAoGCCqGSM49
AwEHoUQDQgAEHgF5FQyrkIgPIz0JBgTkUmSFkTAtE0yOwknU1zN3EKVyfmYbNx7A
jCd76hkPYFEvZgpdNIEtd0PvqGEEAOss6w==
-----END EC PRIVATE KEY-----
PEM

DEFAULT_CERT = OpenSSL::X509::Certificate.new(DEFAULT_CERT_PEM)
DEFAULT_KEY = OpenSSL::PKey.read(DEFAULT_KEY_PEM)
ALT_CERT = OpenSSL::X509::Certificate.new(ALT_CERT_PEM)
ALT_KEY = OpenSSL::PKey.read(ALT_KEY_PEM)

def make_ctx(cert, key, alpn_cb: nil, min_version: nil)
  ctx = OpenSSL::SSL::SSLContext.new
  ctx.add_certificate(cert, key)
  ctx.min_version = min_version if min_version
  ctx.alpn_select_cb = alpn_cb if alpn_cb
  ctx
end

# alpn_expect is [protocol]: the case prints "expected" for that protocol,
# where the protocol differs by library (see the SNI + ALPN cases).
def run_case(label, sni, sctx, alt_ctx, nonblock, client_alpn: nil, alpn_expect: nil)
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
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
      ctx_tag = ssl.context.equal?(alt_ctx) ? "alt" : (ssl.context.equal?(sctx) ? "default" : "other")
      proto = ssl.alpn_protocol
      line = ssl.gets
      if alpn_expect
        shown = proto == alpn_expect[0] ? "expected" : "unexpected #{proto.inspect}"
        ssl.write("ok:#{ctx_tag}:#{shown}:#{line}")
        ssl.close
        "ok:#{ctx_tag}:#{shown}"
      else
        ssl.write("ok:#{ctx_tag}:#{proto}:#{line}")
        ssl.close
        "ok:#{ctx_tag}:#{proto.inspect}"
      end
    rescue => e
      "err:#{e.class}:#{e.message}"
    ensure
      sock.close
    end
  end

  cctx = OpenSSL::SSL::SSLContext.new
  cctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
  cctx.alpn_protocols = client_alpn unless client_alpn.nil?
  sock = TCPSocket.new("127.0.0.1", port)
  ssl = OpenSSL::SSL::SSLSocket.new(sock, cctx)
  ssl.hostname = sni unless sni.nil?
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
    subject = ssl.peer_cert.subject.to_s
    proto = ssl.alpn_protocol
    ssl.write("ping\n")
    reply = ssl.gets
    ssl.close
    shown = proto.inspect
    shown = proto == alpn_expect[0] ? "expected" : "unexpected #{proto.inspect}" if alpn_expect
    "ok:#{subject}:#{shown}:#{reply ? reply.chomp : "eof"}"
  rescue => e
    "err:#{e.class}"
  ensure
    sock.close
  end
  server_res = t.value
  server.close
  leaked = defined?(OpenSSL::SSL::ALPN_SOCKETS) ? !OpenSSL::SSL::ALPN_SOCKETS.empty? : false
  puts "#{label}: server=#{server_res} client=#{client_res} leaked=#{leaked}"
end

# Defaults and set_params.
c0 = OpenSSL::SSL::SSLContext.new
p c0.servername_cb.nil?
cb0 = proc { |_s, _h| nil }
c0.set_params(servername_cb: cb0)
p c0.servername_cb == cb0

# Switch certificate by SNI with proc (destructured args) on blocking and non-blocking TLS 1.3.
seen = []
[false, true].each do |nb|
  alt = make_ctx(ALT_CERT, ALT_KEY, min_version: OpenSSL::SSL::TLS1_3_VERSION)
  sctx = make_ctx(DEFAULT_CERT, DEFAULT_KEY, min_version: OpenSSL::SSL::TLS1_3_VERSION)
  sctx.servername_cb = proc do |ssl, name|
    seen << [ssl.is_a?(OpenSSL::SSL::SSLSocket), name, name.encoding == Encoding::BINARY]
    name == "alt.example" ? alt : nil
  end
  run_case("switch_alt_nb=#{nb}", "alt.example", sctx, alt, nb)
end
p seen

# Lambda receives single [ssl, name] Array argument, matching CRuby.
lambda_shape = nil
alt = make_ctx(ALT_CERT, ALT_KEY)
sctx = make_ctx(DEFAULT_CERT, DEFAULT_KEY)
sctx.servername_cb = lambda do |args|
  lambda_shape = [args.class, args.length, args[0].is_a?(OpenSSL::SSL::SSLSocket), args[1]]
  alt
end
run_case("lambda_arg", "alt.example", sctx, alt, false)
p lambda_shape

# Return nil -> keeps default cert and context.
alt = make_ctx(ALT_CERT, ALT_KEY)
sctx = make_ctx(DEFAULT_CERT, DEFAULT_KEY)
sctx.servername_cb = proc { |_ssl, _name| nil }
run_case("keep_nil", "other.example", sctx, alt, false)

# Return default context itself -> keeps default cert and context.
alt = make_ctx(ALT_CERT, ALT_KEY)
sctx = make_ctx(DEFAULT_CERT, DEFAULT_KEY)
sctx.servername_cb = proc { |_ssl, _name| sctx }
run_case("keep_self", "other.example", sctx, alt, false)

# No client SNI -> callback is not invoked, default cert is served.
called = false
alt = make_ctx(ALT_CERT, ALT_KEY)
sctx = make_ctx(DEFAULT_CERT, DEFAULT_KEY)
sctx.servername_cb = proc { |_ssl, _name| called = true; alt }
run_case("no_client_sni", nil, sctx, alt, false)
puts "no_client_sni_called=#{called}"

# Invalid return value raises ArgumentError on server and fails handshake.
alt = make_ctx(ALT_CERT, ALT_KEY)
sctx = make_ctx(DEFAULT_CERT, DEFAULT_KEY)
sctx.servername_cb = proc { |_ssl, _name| "not-a-context" }
run_case("bad_return", "alt.example", sctx, alt, false)

# Raising inside servername_cb (blocking and non-blocking).
[false, true].each do |nb|
  alt = make_ctx(ALT_CERT, ALT_KEY)
  sctx = make_ctx(DEFAULT_CERT, DEFAULT_KEY)
  sctx.servername_cb = proc { |_ssl, _name| raise OpenSSL::SSL::SSLError, "sni_denied" }
  run_case("cb_raise_nb=#{nb}", "alt.example", sctx, alt, nb)
end

# SNI + ALPN combinations. The protocol depends on the library's order of
# callbacks. OpenSSL calls servername_cb first and then the alpn_select_cb of
# the context servername_cb returned. LibreSSL calls the alpn_select_cb of the
# context given to SSLSocket.new while it reads the ClientHello, before
# servername_cb, and the returned context's alpn_select_cb is not called.
LIBRESSL = OpenSSL::OPENSSL_LIBRARY_VERSION.start_with?("LibreSSL")

# 1) Both contexts have alpn_select_cb -> switched context's ALPN runs.
alt = make_ctx(ALT_CERT, ALT_KEY, alpn_cb: lambda { |_p| "h2" })
sctx = make_ctx(DEFAULT_CERT, DEFAULT_KEY, alpn_cb: lambda { |_p| "http/1.1" })
sctx.servername_cb = proc { |_ssl, name| name == "alt.example" ? alt : nil }
run_case("sni_alpn_both", "alt.example", sctx, alt, false, client_alpn: ["h2", "http/1.1"],
         alpn_expect: [LIBRESSL ? "http/1.1" : "h2"])

# 2) Only default context has alpn_select_cb -> switched context skips ALPN.
alt = make_ctx(ALT_CERT, ALT_KEY)
sctx = make_ctx(DEFAULT_CERT, DEFAULT_KEY, alpn_cb: lambda { |_p| "http/1.1" })
sctx.servername_cb = proc { |_ssl, name| name == "alt.example" ? alt : nil }
run_case("sni_alpn_default_only", "alt.example", sctx, alt, false, client_alpn: ["h2", "http/1.1"],
         alpn_expect: [LIBRESSL ? "http/1.1" : nil])

# 3) Only switched context has alpn_select_cb -> switched context runs ALPN.
alt = make_ctx(ALT_CERT, ALT_KEY, alpn_cb: lambda { |_p| "h2" })
sctx = make_ctx(DEFAULT_CERT, DEFAULT_KEY)
sctx.servername_cb = proc { |_ssl, name| name == "alt.example" ? alt : nil }
run_case("sni_alpn_alt_only", "alt.example", sctx, alt, true, client_alpn: ["h2", "http/1.1"],
         alpn_expect: [LIBRESSL ? nil : "h2"])

# Non-local throw inside servername_cb (blocking and post-:wait_readable accept_nonblock).
[false, true].each do |nonblock|
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  ready = Queue.new
  sctx = make_ctx(DEFAULT_CERT, DEFAULT_KEY)
  sctx.servername_cb = proc { |_ssl, _name| throw :abort, :sni_aborted }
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
  csock = TCPSocket.new("127.0.0.1", port)
  ready.pop
  cssl = OpenSSL::SSL::SSLSocket.new(csock, cctx)
  cssl.hostname = "alt.example"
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
  leaked = defined?(OpenSSL::SSL::ALPN_SOCKETS) ? !OpenSSL::SSL::ALPN_SOCKETS.empty? : false
  puts "throw_in_cb_nb=#{nonblock}: server=#{sres} leaked=#{leaked}"
end

# Driving a mid-handshake server socket via read_nonblock or write_nonblock.
def run_mid_io_case(label, op, cb)
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  ready = Queue.new
  sctx = make_ctx(DEFAULT_CERT, DEFAULT_KEY)
  sctx.servername_cb = cb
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
              res = "data:#{r.inspect}"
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
              res = "wrote:#{r}"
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
  csock = TCPSocket.new("127.0.0.1", port)
  ready.pop
  cssl = OpenSSL::SSL::SSLSocket.new(csock, cctx)
  client_cn = nil
  cssl.hostname = "alt.example"
  begin
    cssl.connect
    client_cn = cssl.peer_cert.subject.to_s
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
  leaked = defined?(OpenSSL::SSL::ALPN_SOCKETS) ? !OpenSSL::SSL::ALPN_SOCKETS.empty? : false
  puts "#{label}: server=#{sres} client_cn=#{client_cn.inspect} leaked=#{leaked}"
end

alt_mid = make_ctx(ALT_CERT, ALT_KEY)
run_mid_io_case("mid_read_nb_ok", :read_nb, proc { |_s, _h| alt_mid })
run_mid_io_case("mid_write_nb_ok", :write_nb, proc { |_s, _h| alt_mid })
run_mid_io_case("mid_read_nb_raise", :read_nb, proc { |_s, _h| raise ArgumentError, "bad_sni" })
run_mid_io_case("mid_write_nb_throw", :write_nb, proc { |_s, _h| throw :abort, :from_write_nb })

# The context servername_cb returns gives the handshake its certificate and
# key. Its protocol bounds and verify_mode do not govern the handshake under
# way: the bounds and verify_mode of the context given to SSLSocket.new do, as
# in CRuby, whose callback only calls SSL_set_SSL_CTX.
def run_policy_case(label, sctx, client_max: nil)
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  t = Thread.new do
    sock = server.accept
    ssl = OpenSSL::SSL::SSLSocket.new(sock, sctx)
    begin
      ssl.accept
      res = "ok:#{ssl.ssl_version}:peer_cert=#{ssl.peer_cert ? "yes" : "no"}"
      begin
        ssl.write("x")
      rescue => _e
      end
      res
    rescue OpenSSL::SSL::SSLError => _e
      "err:OpenSSL::SSL::SSLError"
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
  cctx.max_version = client_max if client_max
  csock = TCPSocket.new("127.0.0.1", port)
  cssl = OpenSSL::SSL::SSLSocket.new(csock, cctx)
  cssl.hostname = "alt.example"
  begin
    cssl.connect
    cssl.read(1)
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
  puts "#{label}: server=#{sres}"
end

TLS12 = OpenSSL::SSL::TLS1_2_VERSION
TLS13 = OpenSSL::SSL::TLS1_3_VERSION
NEED_CERT = OpenSSL::SSL::VERIFY_PEER | OpenSSL::SSL::VERIFY_FAIL_IF_NO_PEER_CERT
client_store = OpenSSL::X509::Store.new
client_store.add_cert(DEFAULT_CERT)

def make_verify_ctx(cert, key, mode, store)
  ctx = make_ctx(cert, key)
  ctx.verify_mode = mode
  ctx.cert_store = store if store
  ctx
end

# A TLS 1.2 client: a context that needs TLS 1.3 refuses it when it is the
# socket's own, and the default context's bounds decide after a switch.
run_policy_case("bounds_direct_13", make_ctx(ALT_CERT, ALT_KEY, min_version: TLS13), client_max: TLS12)
alt = make_ctx(ALT_CERT, ALT_KEY, min_version: TLS13)
sctx = make_ctx(DEFAULT_CERT, DEFAULT_KEY, min_version: TLS12)
sctx.servername_cb = proc { |_ssl, _name| alt }
run_policy_case("bounds_switch_12_to_13", sctx, client_max: TLS12)
alt = make_ctx(ALT_CERT, ALT_KEY, min_version: TLS12)
sctx = make_ctx(DEFAULT_CERT, DEFAULT_KEY, min_version: TLS13)
sctx.servername_cb = proc { |_ssl, _name| alt }
run_policy_case("bounds_switch_13_to_12", sctx, client_max: TLS12)

# A client with no certificate: a context that needs one refuses it when it is
# the socket's own, and the default context's verify_mode decides after a
# switch.
run_policy_case("verify_direct_need_cert", make_verify_ctx(ALT_CERT, ALT_KEY, NEED_CERT, client_store))
alt = make_verify_ctx(ALT_CERT, ALT_KEY, NEED_CERT, client_store)
sctx = make_verify_ctx(DEFAULT_CERT, DEFAULT_KEY, OpenSSL::SSL::VERIFY_NONE, nil)
sctx.servername_cb = proc { |_ssl, _name| alt }
run_policy_case("verify_switch_none_to_need_cert", sctx)
alt = make_verify_ctx(ALT_CERT, ALT_KEY, OpenSSL::SSL::VERIFY_NONE, nil)
sctx = make_verify_ctx(DEFAULT_CERT, DEFAULT_KEY, NEED_CERT, client_store)
sctx.servername_cb = proc { |_ssl, _name| alt }
run_policy_case("verify_switch_need_cert_to_none", sctx)

# servername_cb written while accept_nonblock waits for the ClientHello:
# SSLSocket.new froze the context, so the writer raises FrozenError, the
# callback set before stays, and the handshake completes.
alt = make_ctx(ALT_CERT, ALT_KEY)
sctx = make_ctx(DEFAULT_CERT, DEFAULT_KEY)
sctx.servername_cb = proc { |_ssl, _name| alt }
server = TCPServer.new("127.0.0.1", 0)
csock = TCPSocket.new("127.0.0.1", server.addr[1])
sock = server.accept
ssl = OpenSSL::SSL::SSLSocket.new(sock, sctx)
first = ssl.accept_nonblock(exception: false)
clear = begin
  sctx.servername_cb = nil
  "written"
rescue FrozenError => e
  "#{e.class}: #{e.message.sub(/: #<.*/m, "")}"
end
ct = Thread.new do
  cctx = OpenSSL::SSL::SSLContext.new
  cctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
  cssl = OpenSSL::SSL::SSLSocket.new(csock, cctx)
  cssl.hostname = "alt.example"
  begin
    cssl.connect
    "ok"
  rescue => e
    "err:#{e.class}"
  end
end
sres = begin
  loop do
    r = ssl.accept_nonblock(exception: false)
    break if r == ssl
    if r == :wait_readable
      IO.select([sock], nil, nil, 5)
    else
      IO.select(nil, [sock], nil, 5)
    end
  end
  "ok"
rescue => e
  "err:#{e.class}"
end
puts "cleared_cb_mid_accept: first=#{first.inspect} clear=#{clear} server=#{sres} client=#{ct.value}"
ssl.close
sock.close unless sock.closed?
csock.close unless csock.closed?
server.close

# servername_cb assigned after accept_nonblock starts: the writer raises
# FrozenError, and the handshake completes on the default context.
late_called = false
alt = make_ctx(ALT_CERT, ALT_KEY)
sctx = make_ctx(DEFAULT_CERT, DEFAULT_KEY)
server = TCPServer.new("127.0.0.1", 0)
csock = TCPSocket.new("127.0.0.1", server.addr[1])
sock = server.accept
ssl = OpenSSL::SSL::SSLSocket.new(sock, sctx)
first = ssl.accept_nonblock(exception: false)
late = begin
  sctx.servername_cb = proc { |_ssl, _name| late_called = true; alt }
  "written"
rescue FrozenError => e
  "#{e.class}: #{e.message.sub(/: #<.*/m, "")}"
end
ct = Thread.new do
  cctx = OpenSSL::SSL::SSLContext.new
  cctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
  cssl = OpenSSL::SSL::SSLSocket.new(csock, cctx)
  cssl.hostname = "alt.example"
  begin
    cssl.connect
    cssl.peer_cert.subject.to_s
  rescue => e
    "err:#{e.class}"
  end
end
sres = begin
  loop do
    r = ssl.accept_nonblock(exception: false)
    break if r == ssl
    if r == :wait_readable
      IO.select([sock], nil, nil, 5)
    else
      IO.select(nil, [sock], nil, 5)
    end
  end
  "ok:#{ssl.context.equal?(sctx) ? "default" : "other"}"
rescue => e
  "err:#{e.class}"
end
puts "late_cb_mid_accept: first=#{first.inspect} late=#{late} server=#{sres} client=#{ct.value} called=#{late_called} cb=#{sctx.servername_cb.inspect}"
ssl.close
sock.close unless sock.closed?
csock.close unless csock.closed?
server.close

# The context servername_cb returned is frozen by the switch.
puts "switched_ctx_frozen=#{alt_mid.frozen?}"
