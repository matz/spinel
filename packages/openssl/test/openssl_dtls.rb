# DTLS on a pair of connected UDP sockets. Pin 1.2 so the same test runs
# with and without DTLS 1.3. The first ClientHello is deliberately lost.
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

CA_PEM = <<~PEM
-----BEGIN CERTIFICATE-----
MIIBjzCCATWgAwIBAgIUI9ic9bX/0AmUyUWTCXiglCPfR0UwCgYIKoZIzj0EAwIw
HDEaMBgGA1UEAwwRSGFuIFJpdmVyIFRlc3QgQ0EwIBcNMjYxMDE3MTMxNTUzWhgP
MjEyNjA5MjMxMzE1NTNaMBwxGjAYBgNVBAMMEUhhbiBSaXZlciBUZXN0IENBMFkw
EwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEE4L0e4gJjpuc16X4tfwznrmlc4D+z3vQ
fGOiB2cJwwEhNaWDNk95IGW5n5WF64ObqEYcFpokFyWur1o4maXi1KNTMFEwHQYD
VR0OBBYEFKO6NMRxipdePH6frAL8zA4vlUrRMB8GA1UdIwQYMBaAFKO6NMRxipde
PH6frAL8zA4vlUrRMA8GA1UdEwEB/wQFMAMBAf8wCgYIKoZIzj0EAwIDSAAwRQIg
XYulJlIdEJaj58GW085QwX6x3q2emzlns3++66sg1bsCIQCx71OOJjZW1fB6A8vh
c9tqElaq1Z6KVZ3MlZ1IgrVQpQ==
-----END CERTIFICATE-----
PEM

class DatagramContext < OpenSSL::SSL::SSLContext
end

def socket_pair
  host = "127.0.0.1"
  a = UDPSocket.new
  b = UDPSocket.new
  a.bind(host, 0)
  b.bind(host, 0)
  a.connect(host, b.addr[1])
  b.connect(host, a.addr[1])
  yield a, b
ensure
  a.close
  b.close
end

# A timed-out SSL_write can leave a partly sent record inside libssl.
# Spinel discards that connection. With ruby/openssl 4.1.0, a different
# string of the same size can instead complete the old record.
def check_tls_timeout
  a, b = UNIXSocket.pair
  a.setsockopt(Socket::SOL_SOCKET, Socket::SO_SNDBUF, 4096)
  server_ctx = OpenSSL::SSL::SSLContext.new
  server_ctx.add_certificate(OpenSSL::X509::Certificate.new(LEAF_PEM), OpenSSL::PKey.read(KEY_PEM))
  client_ctx = OpenSSL::SSL::SSLContext.new
  client_ctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
  server = OpenSSL::SSL::SSLSocket.new(b, server_ctx)
  client = OpenSSL::SSL::SSLSocket.new(a, client_ctx)
  begin
    client.connect(timeout: -1)
    raise "negative TLS timeout"
  rescue ArgumentError
  end
  client.timeout = false
  begin
    client.connect
    raise "invalid IO timeout"
  rescue TypeError
  end
  client.timeout = 5
  t = Thread.new { server.accept(timeout: 5) }
  client.connect
  t.value

  client.timeout = 0.05
  server.timeout = 5
  data = "A" * 1024
  sent = 0
  begin
    1024.times { sent += client.syswrite(data) }
    raise "send buffer never filled"
  rescue IO::TimeoutError
  end
  while sent > 0
    sent -= server.sysread(1024).bytesize
  end
  begin
    client.syswrite("B" * 1024)
    raise "reused a pending write"
  rescue OpenSSL::SSL::SSLError => e
    raise unless e.message == "not connected"
  end
  client.close
  raise "lost ownership" if a.closed?
  server.close
ensure
  a.close
  b.close
end
check_tls_timeout if defined?(OpenSSL::NativeTLS)

# A servername callback can supply a certificate from a TLS context.
# Lose the first server flight and leave the client silent. Only the
# DTLS timer can cause a second flight before the accept timeout.
def check_sni_timer
  socket_pair do |a, b|
    ctx = OpenSSL::SSL::SSLContext.dtls
    ctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
    ctx.max_version = :DTLS1_2
    alt = OpenSSL::SSL::SSLContext.new
    alt.add_certificate(OpenSSL::X509::Certificate.new(LEAF_PEM), OpenSSL::PKey.read(KEY_PEM))
    ctx.servername_cb = lambda { |pair| alt }
    cctx = OpenSSL::SSL::SSLContext.dtls
    cctx.max_version = :DTLS1_2
    cctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
    client = OpenSSL::SSL::DTLSSocket.new(a, cctx)
    client.hostname = "turn.jayang-dong.example"
    server = OpenSSL::SSL::DTLSSocket.new(b, ctx)
    raise "ClientHello" unless client.connect_nonblock(exception: false) == :wait_readable
    t = Thread.new do
      begin
        server.accept(timeout: 2.5)
      rescue IO::TimeoutError
        nil
      end
    end
    raise "first flight" unless IO.select([a], nil, nil, 2)
    while IO.select([a], nil, nil, 0.03)
      a.recvfrom(65536)
    end
    t.value
    raise "SNI context" unless server.context.equal?(alt)
    raise "no retransmission" unless IO.select([a], nil, nil, 0.05)
    client.close
    server.close
  end
end

def check_dtls
  check_sni_timer
  ctx = OpenSSL::SSL::SSLContext.dtls
  ctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
  [:DTLS, :DTLS1_, :DTLS1_4].each do |name|
    begin
      ctx.min_version = name
      raise "expected unknown protocol"
    rescue ArgumentError
    end
  end
  raise "subclass" unless DatagramContext.dtls.instance_of?(DatagramContext)
  ctx.min_version = OpenSSL::SSL::DTLS1_2_VERSION
  ctx.max_version = :DTLS1_2
  ctx.add_certificate(OpenSSL::X509::Certificate.new(LEAF_PEM), OpenSSL::PKey.read(KEY_PEM))

  socket_pair do |a, b|
    cctx = OpenSSL::SSL::SSLContext.dtls
    cctx.max_version = "DTLS1_2"
    cctx.verify_mode = OpenSSL::SSL::VERIFY_PEER
    cctx.cert_store = OpenSSL::X509::Store.new
    cctx.cert_store.add_cert(OpenSSL::X509::Certificate.new(CA_PEM))
    client = OpenSSL::SSL::DTLSSocket.new(a, cctx, sync_close: true)
    server = OpenSSL::SSL::DTLSSocket.new(b, ctx)
    raise "socket" unless client.to_io.equal?(a)
    raise "idle timer" unless server.event_timeout.nil? && server.handle_events.nil?
    t = Thread.new do
      raise "no hello" unless IO.select([b], nil, nil, 5)
      b.recvfrom(65536)
      server.accept(timeout: 5)
    end
    client.connect(timeout: 5)
    t.value
    raise "version" unless client.ssl_version == "DTLSv1.2" && server.ssl_version == client.ssl_version
    raise "peer" unless client.peer_cert.to_der == OpenSSL::X509::Certificate.new(LEAF_PEM).to_der
    server.timeout = 0.02
    raise "timeout" unless b.timeout == server.timeout && server.timeout == 0.02
    begin
      server.sysread(100)
      raise "expected read timeout"
    rescue IO::TimeoutError
    end
    server.timeout = 2
    client.timeout = 2
    client.syswrite("abc")
    client.write("def")
    raise "partial read" unless server.sysread(1) == "a" && server.pending == 2
    raise "first record" unless server.sysread(100) == "bc"
    raise "second record" unless server.read(3) == "def"
    server.syswrite("reply")
    raise "reply" unless client.sysread(100) == "reply"
    client.close
    raise "sync_close" unless a.closed?
    begin
      server.sysread(100)
      raise "expected EOF"
    rescue EOFError
    end
    raise "buffered EOF" unless server.eof?
    server.close
  end

  socket_pair do |a, b|
    c = OpenSSL::SSL::DTLSSocket.new(a)
    raise "default context" unless c.context.is_a?(OpenSSL::SSL::SSLContext)
    raise "nonblock" unless c.connect_nonblock(exception: false) == :wait_readable
    raise "timer" unless c.event_timeout.is_a?(Float)
    raise "events" unless c.handle_events.nil?
    c.close
  end

  socket_pair do |a, b|
    c = OpenSSL::SSL::DTLSSocket.new(a)
    begin
      c.connect(timeout: 0.02)
      raise "expected connect timeout"
    rescue IO::TimeoutError
    end
    c.close
  end

  # A build can know the name while the protocol is disabled.
  newest = OpenSSL::SSL::SSLContext.dtls
  begin
    newest.verify_mode = OpenSSL::SSL::VERIFY_NONE
    newest.min_version = :DTLS1_3
  rescue ArgumentError, OpenSSL::SSL::SSLError
    return
  end
  socket_pair do |a, b|
    latest = OpenSSL::SSL::SSLContext.dtls
    latest.add_certificate(OpenSSL::X509::Certificate.new(LEAF_PEM), OpenSSL::PKey.read(KEY_PEM))
    c = OpenSSL::SSL::DTLSSocket.new(a, newest)
    s = OpenSSL::SSL::DTLSSocket.new(b, latest)
    t = Thread.new { s.accept(timeout: 5) }
    c.connect(timeout: 5)
    t.value
    raise "DTLS 1.3" unless c.ssl_version == "DTLSv1.3" && s.ssl_version == c.ssl_version
    c.close
    s.close
  end
end

# The application owns the transport. It need not offer fileno or to_io.
class PacketTransport
  attr_reader :sent, :reads

  def initialize(socket)
    @socket = socket
    @sent = 0
    @reads = 0
  end

  def write_nonblock(bytes, exception: true)
    raise "blocking write" if exception
    @sent += 1
    @socket.write_nonblock(bytes, exception: false)
  end

  def read_nonblock(size, buffer, exception: true)
    raise "blocking read" if exception
    @reads += 1
    @socket.read_nonblock(size, buffer, exception: false)
  end

  def wait_readable(seconds)
    IO.select([@socket], nil, nil, seconds)
  end

  def wait_writable(seconds)
    IO.select(nil, [@socket], nil, seconds)
  end

  def close = @socket.close
  def closed? = @socket.closed?
end

# Lose the first ClientHello and block its retransmission once. The
# client must retry the same datagram when writable, before another read.
class LossyTransport < PacketTransport
  attr_reader :retried

  def write_nonblock(bytes, exception: true)
    if !@lost
      @lost = true
      return bytes.bytesize
    elsif !@blocked
      @blocked = bytes.dup
      return :wait_writable
    elsif !@retried
      raise "wrong retry" unless @ready && bytes == @blocked
      @retried = true
    end
    super(bytes, exception: exception)
  end

  def wait_readable(seconds)
    raise "lost retransmission" if @blocked && !@retried
    super(seconds)
  end

  def wait_writable(seconds)
    @ready = true
    super(seconds)
  end
end

def check_io
  socket_pair do |a, b|
    left = defined?(OpenSSL::NativeTLS) ? LossyTransport.new(a) : PacketTransport.new(a)
    right = PacketTransport.new(b)
    ctx = OpenSSL::SSL::SSLContext.dtls
    ctx.max_version = :DTLS1_2
    ctx.add_certificate(OpenSSL::X509::Certificate.new(LEAF_PEM), OpenSSL::PKey.read(KEY_PEM))
    cctx = OpenSSL::SSL::SSLContext.dtls
    cctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
    cctx.max_version = :DTLS1_2
    client = OpenSSL::SSL::DTLSSocket.new(left, cctx, sync_close: true)
    server = OpenSSL::SSL::DTLSSocket.new(right, ctx)
    raise "wrong transport" unless client.to_io.equal?(left)
    raise "timeout" unless client.timeout.nil?
    t = Thread.new { server.accept(timeout: 5) }
    client.connect(timeout: 5)
    t.value
    raise "callback" if left.sent == 0 || right.reads == 0
    raise "no retry" if defined?(OpenSSL::NativeTLS) && !left.retried
    raise "nonblock" unless server.read_nonblock(100, exception: false) == :wait_readable
    client.syswrite("a\0b")
    client.syswrite("def")
    raise "datagram 1" unless server.sysread(100) == "a\0b"
    raise "datagram 2" unless server.sysread(100) == "def"
    server.syswrite("reply")
    raise "reply" unless client.sysread(100) == "reply"
    client.close
    raise "sync_close" unless left.closed?
    raise "EOF" unless server.eof?
    server.close
    raise "ownership" if right.closed?
  end
end

class DatagramLimit
  def initialize(size)
    @size = size
  end

  def to_int = @size
end

# Inspect the server flight at the receiving UDP socket. The two
# connections share a context but have different per-socket limits.
def check_mtu
  ctx = OpenSSL::SSL::SSLContext.dtls
  ctx.max_version = :DTLS1_2
  ctx.options |= OpenSSL::SSL::OP_NO_QUERY_MTU
  ctx.add_certificate(OpenSSL::X509::Certificate.new(LEAF_PEM), OpenSSL::PKey.read(KEY_PEM))
  [300, 1200].each do |size|
    socket_pair do |a, b|
      cctx = OpenSSL::SSL::SSLContext.dtls
      cctx.max_version = :DTLS1_2
      client = OpenSSL::SSL::DTLSSocket.new(a, cctx)
      server = OpenSSL::SSL::DTLSSocket.new(b, ctx)
      server.mtu = DatagramLimit.new(size)
      begin
        server.mtu = DatagramLimit.new("1200")
        raise "invalid to_int accepted"
      rescue TypeError
      end
      begin
        server.mtu = 0
        raise "zero MTU accepted"
      rescue OpenSSL::SSL::SSLError
      end
      raise "client" unless client.connect_nonblock(exception: false) == :wait_readable
      raise "no ClientHello" unless IO.select([b], nil, nil, 2)
      raise "server" unless server.accept_nonblock(exception: false) == :wait_readable
      raise "no flight" unless IO.select([a], nil, nil, 2)
      largest = 0
      while IO.select([a], nil, nil, 0.02)
        n = a.recvfrom(65536)[0].bytesize
        largest = n if n > largest
      end
      raise "MTU ignored" if largest == 0 || largest > size
      raise "MTU leaked" if size == 1200 && largest <= 300
      client.close
      server.close
    end
  end
end

def check_srtp
  profile = "SRTP_AES128_CM_SHA1_80"
  cctx = OpenSSL::SSL::SSLContext.dtls
  cctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
  cctx.max_version = :DTLS1_2
  list = profile.dup
  cctx.srtp_profiles = list
  list.replace("invalid")
  begin
    cctx.srtp_profiles = "invalid"
    raise "unknown profile accepted"
  rescue OpenSSL::SSL::SSLError
  end
  begin
    cctx.srtp_profiles = "bad\0name"
    raise "embedded NUL accepted"
  rescue ArgumentError
  end
  [true, false].each do |offer|
    ctx = OpenSSL::SSL::SSLContext.dtls
    ctx.add_certificate(OpenSSL::X509::Certificate.new(LEAF_PEM), OpenSSL::PKey.read(KEY_PEM))
    ctx.srtp_profiles = "SRTP_AEAD_AES_128_GCM:#{profile}" if offer
    socket_pair do |a, b|
      client = OpenSSL::SSL::DTLSSocket.new(a, cctx)
      server = OpenSSL::SSL::DTLSSocket.new(b, ctx)
      raise "profile before handshake" unless client.srtp_profile.nil?
      t = Thread.new { server.accept(timeout: 5) }
      client.connect(timeout: 5)
      t.value
      expected = offer ? profile : nil
      raise "client profile" unless client.srtp_profile == expected
      raise "server profile" unless server.srtp_profile == expected
      if offer
        label = "EXTRACTOR-dtls_srtp"
        key = client.export_keying_material(label, 60)
        raise "export" unless key.bytesize == 60 && key == server.export_keying_material(label, 60)
      end
      client.close
      server.close
    end
  end
end

if defined?(OpenSSL::NativeTLS)
  if OpenSSL::NativeTLS.dtls_version != 0
    check_dtls
    check_mtu
    check_io
  end
  check_srtp if OpenSSL::NativeTLS.srtp_supported != 0
elsif defined?(OpenSSL::SSL::DTLSSocket)
  check_dtls
  check_mtu
  check_io
  check_srtp if OpenSSL::SSL::SSLContext.method_defined?(:srtp_profiles=)
end
puts "ok"
