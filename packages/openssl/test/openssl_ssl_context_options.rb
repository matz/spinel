# The SSLContext settings that reach libssl: ciphers=, options=, ca_file=,
# ca_path=, timeout=, session_id_context= and session_cache_mode=, with the
# deprecated ssl_version=. Each one is read back, and the ones with an effect
# are shown over a handshake on loopback.
require "openssl"
require "socket"
require "tmpdir"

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

SSL = OpenSSL::SSL
leaf = OpenSSL::X509::Certificate.new(LEAF_PEM)
key = OpenSSL::PKey.read(KEY_PEM)
AES128 = "ECDHE-ECDSA-AES128-GCM-SHA256"
AES256 = "ECDHE-ECDSA-AES256-GCM-SHA384"

def server_ctx(leaf, key)
  ctx = SSL::SSLContext.new
  ctx.cert = leaf
  ctx.key = key
  ctx.max_version = :TLS1_2
  ctx
end

# One handshake: the server context against the client context. The answer is
# the protocol and cipher the client got, or the class of the error on either
# side.
def handshake(server_ctx, client_ctx)
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  t = Thread.new do
    sock = server.accept
    ssl = SSL::SSLSocket.new(sock, server_ctx)
    begin
      ssl.accept
      ssl.write("ok\n")
      ssl.close
      "accepted"
    rescue SSL::SSLError => e
      "server: #{e.class}"
    ensure
      sock.close
    end
  end
  sock = TCPSocket.new("127.0.0.1", port)
  ssl = SSL::SSLSocket.new(sock, client_ctx)
  result = begin
    ssl.connect
    ssl.gets
    r = [ssl.ssl_version, ssl.cipher[0]]
    ssl.close
    r
  rescue SSL::SSLError => e
    "client: #{e.class}"
  end
  sock.close
  [result, t.value]
ensure
  server.close
end

def client_ctx
  ctx = SSL::SSLContext.new
  ctx.verify_mode = SSL::VERIFY_NONE
  ctx.max_version = :TLS1_2
  ctx
end

# The readers of a context nothing was set on.
ctx = SSL::SSLContext.new
p [ctx.ciphers.empty?, ctx.ciphers.first.size, ctx.ciphers.first[1]]
p [ctx.ca_file, ctx.ca_path, ctx.timeout, ctx.session_id_context]
p ctx.session_cache_mode == SSL::SSLContext::SESSION_CACHE_SERVER
p ctx.options.is_a?(Integer)
p [SSL::SSLContext::SESSION_CACHE_OFF, SSL::SSLContext::SESSION_CACHE_CLIENT,
   SSL::SSLContext::SESSION_CACHE_SERVER, SSL::SSLContext::SESSION_CACHE_BOTH]

# ciphers= takes a String or an Array of names or of the entries ciphers answers.
ctx.ciphers = AES128
p ctx.ciphers.map { |c| c[0] }.include?(AES128)
p ctx.ciphers.map { |c| c[0] }.include?(AES256)
ctx.ciphers = [AES128, AES256]
p ctx.ciphers.map { |c| c[0] }.include?(AES256)
ctx.ciphers = [[AES256, "TLSv1.2", 256, 256]]
p ctx.ciphers.map { |c| c[0] }.include?(AES128)
p ctx.ciphers.find { |c| c[0] == AES256 }
begin
  ctx.ciphers = "NO-SUCH-CIPHER"
rescue SSL::SSLError => e
  p e.class
end
begin
  ctx.ciphers = 5
rescue TypeError => e
  p e.message
end

# options= and the constants; nil sets OP_ALL.
ctx.options = SSL::OP_NO_COMPRESSION
p ctx.options == SSL::OP_NO_COMPRESSION
ctx.options |= SSL::OP_NO_TICKET
p ctx.options & SSL::OP_NO_TICKET == SSL::OP_NO_TICKET
ctx.options = nil
p ctx.options == SSL::OP_ALL

# The settings kept as given.
ctx.timeout = 30
ctx.ca_file = "ca.pem"
ctx.ca_path = "/etc/certs"
ctx.session_id_context = "app"
ctx.session_cache_mode = SSL::SSLContext::SESSION_CACHE_OFF
p [ctx.timeout, ctx.ca_file, ctx.ca_path, ctx.session_id_context, ctx.session_cache_mode]

# ssl_version= takes a method name, with an _client or _server suffix.
[:SSLv23, "TLSv1_2", :TLSv1_2_client, :TLSv1_1_server].each do |name|
  ctx.ssl_version = name
  p name
end
%w[Nope TLS TLSv1_3].each do |name|
  begin
    ctx.ssl_version = name
  rescue ArgumentError => e
    p e.message
  end
end
begin
  ctx.ssl_version = 5
rescue TypeError => e
  p e.message
end
p SSL::SSLContext.new(:TLSv1_2).is_a?(SSL::SSLContext)
p ctx.respond_to?(:ssl_version)

# A cipher list both sides accept, and lists that share none.
s = server_ctx(leaf, key)
c = client_ctx
s.ciphers = AES128
c.ciphers = AES128
p handshake(s, c)
s = server_ctx(leaf, key)
c = client_ctx
s.ciphers = AES128
c.ciphers = AES256
p handshake(s, c)[1]
s = server_ctx(leaf, key)
c = client_ctx
s.ciphers = [AES256, AES128]
c.ciphers = AES256
p handshake(s, c)

# options= on the client: no TLS 1.3, so TLS 1.2 is negotiated. A context
# that has made a connection is frozen in CRuby, so each handshake has its own.
def tls13_server(leaf, key)
  s = server_ctx(leaf, key)
  s.max_version = nil
  s
end
c = client_ctx
c.max_version = nil
p handshake(tls13_server(leaf, key), c)[0][0]
c = client_ctx
c.max_version = nil
c.options = SSL::OP_ALL | SSL::OP_NO_TLSv1_3
p handshake(tls13_server(leaf, key), c)[0][0]

# ssl_version= bounds both versions.
s = server_ctx(leaf, key)
s.max_version = nil
c = client_ctx
c.max_version = nil
c.ssl_version = :TLSv1_2
p handshake(s, c)[0][0]

# ca_file= and ca_path= give a client that verifies its trust anchors.
Dir.mktmpdir do |dir|
  file = File.join(dir, "ca.pem")
  File.write(file, CA_PEM)
  c = client_ctx
  c.verify_mode = SSL::VERIFY_PEER
  c.verify_hostname = false
  p handshake(server_ctx(leaf, key), c)[0].class
  c = client_ctx
  c.verify_mode = SSL::VERIFY_PEER
  c.verify_hostname = false
  c.ca_file = file
  p handshake(server_ctx(leaf, key), c)[0].class
  c = client_ctx
  c.verify_mode = SSL::VERIFY_PEER
  c.verify_hostname = false
  c.ca_path = dir
  p handshake(server_ctx(leaf, key), c)[0].class
end

# timeout=, session_id_context= and session_cache_mode= on the server.
s = server_ctx(leaf, key)
s.timeout = 60
s.session_id_context = "loopback"
s.session_cache_mode = SSL::SSLContext::SESSION_CACHE_SERVER
p handshake(s, client_ctx)[1]
