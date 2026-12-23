# SSLContext settings at their edges: a ca_file or ca_path holding a newline
# or a NUL, a cert_store beside a ca_file, the conversions options=,
# session_cache_mode= and timeout= make, and the empty and nil cipher lists.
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


def try
  yield
rescue Exception => e
  "#{e.class}: #{e.message}"
end

def tryc
  yield
rescue Exception => e
  e.class.to_s
end

# handshake that answers an error from the client side as the error's text
def shake(server_ctx, client_ctx, side = false)
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  t = Thread.new do
    sock = nil
    begin
      sock = server.accept
      ssl = SSL::SSLSocket.new(sock, server_ctx)
      ssl.accept
      ssl.write("ok\n")
      ssl.close
      "accepted"
    rescue SSL::SSLError, SystemCallError, IOError, TypeError, ArgumentError => e
      "server: #{e.class}: #{e.message}"
    ensure
      sock.close if sock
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
  rescue SSL::SSLError, SystemCallError => e
    "#{e.class}: #{e.message}"
  end
  sock.close
  v = t.value
  server.close
  side ? v : result
end

def vctx
  ctx = SSL::SSLContext.new
  ctx.verify_mode = SSL::VERIFY_PEER
  ctx.verify_hostname = false
  ctx.max_version = :TLS1_2
  ctx
end

def verdict(r)
  r.is_a?(String) ? r.split(": ")[0] : "connected"
end

dir = Dir.mktmpdir
good = File.join(dir, "ca.pem")
File.write(good, CA_PEM)
other = File.join(dir, "other.pem")
File.write(other, LEAF_PEM)

puts "== ca_file with a newline stays one name"
c = vctx
c.ca_file = other + "\nf:" + good
p tryc { verdict(shake(server_ctx(leaf, key), c)) }
c = vctx
c.ca_file = good + "\no:0\n"
p tryc { verdict(shake(server_ctx(leaf, key), c)) }
c = vctx
c.ca_path = dir + "\np:" + dir
p tryc { verdict(shake(server_ctx(leaf, key), c)) }
nl = File.join(dir, "ca\nline.pem")
File.write(nl, CA_PEM)
c = vctx
c.ca_file = nl
p tryc { verdict(shake(server_ctx(leaf, key), c)) }
c = vctx
c.ca_file = good
p try { c.ciphers = AES128 + "\nc:" + AES256 }
p tryc { verdict(shake(server_ctx(leaf, key), c)) }

puts "== a NUL"
c = vctx
c.ca_file = good + "\0" + other
p c.ca_file == good + "\0" + other
p try { shake(server_ctx(leaf, key), c) }
c = vctx
c.ca_path = dir + "\0"
p try { shake(server_ctx(leaf, key), c) }
c = vctx
c.ca_file = 5
p try { shake(server_ctx(leaf, key), c) }

puts "== a cert_store beside a ca_file"
st = OpenSSL::X509::Store.new
c = vctx
c.cert_store = st
c.ca_file = good
p tryc { verdict(shake(server_ctx(leaf, key), c)) }
st = OpenSSL::X509::Store.new
st.add_cert(OpenSSL::X509::Certificate.new(CA_PEM))
c = vctx
c.cert_store = st
c.ca_file = other
p tryc { verdict(shake(server_ctx(leaf, key), c)) }

puts "== options="
c = SSL::SSLContext.new
p try { c.options = "x" }
p try { c.options = :a }
p try { c.options = 1.5; c.options }
p try { c.options = -1; c.options }
p try { c.options = 2**64; c.options }
p try { c.options = 2**63; c.options }

puts "== session_cache_mode="
p try { c.session_cache_mode = "x" }
p try { c.session_cache_mode = nil }
p try { c.session_cache_mode = 1.5; c.session_cache_mode }
p try { c.session_cache_mode = -1; c.session_cache_mode }

puts "== ciphers="
p try { c.ciphers = "" }
p try { c.ciphers = [] }
p try { c.ciphers = "NO-SUCH-CIPHER" }
c.ciphers = AES128
n = c.ciphers.size
p try { c.ciphers = nil; c.ciphers.size == n }

p try { c.ciphers = AES128 + "\0:NULL" }
p try { c.ciphers = [AES128 + "\0", AES256] }
p try { c.ciphers = [[AES128 + "\0", "TLSv1.2", 128, 128]] }

puts "== timeout="
c = client_ctx
c.timeout = 1.5
p c.timeout
p tryc { verdict(shake(server_ctx(leaf, key), c)) }
c = client_ctx
c.timeout = "x"
p try { shake(server_ctx(leaf, key), c) }
s = server_ctx(leaf, key)
s.timeout = 2.5
p try { shake(s, client_ctx) }

puts "== session_id_context"
c = client_ctx
c.session_id_context = 5
p try { shake(server_ctx(leaf, key), c) }
s = server_ctx(leaf, key)
s.session_id_context = "x" * 40
p try { shake(s, client_ctx, true) }
s = server_ctx(leaf, key)
s.session_id_context = "a\nb"
p try { shake(s, client_ctx) }
# setup checks the session id context: past 32 bytes it raises, after the
# freeze, so a second setup returns nil
s = OpenSSL::SSL::SSLContext.new
s.session_id_context = "x" * 33
p try { s.setup }
p s.frozen?, s.setup
s = OpenSSL::SSL::SSLContext.new
s.session_id_context = "y" * 32
p s.setup
