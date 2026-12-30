# Writers of SSLContext, Cipher and X509::StoreContext give their argument, as
# CRuby's do, when they are called with send or through a Method, not what they
# stored.
require "openssl"
require "socket"

# Has the same writers, so a call on either class finds its method at run time.
class Settings
  def verify_mode=(v); @verify_mode = v; end
  def min_version=(v); @min_version = v; end
  def max_version=(v); @max_version = v; end
  def padding=(v); @padding = v; end
  def iv_len=(v); @iv_len = v; end
  def error=(v); @error = v; end
end

def verify_mode(x, v) = [x.send(:verify_mode=, v), x.method(:verify_mode=).call(v)]
def min_version(x, v) = [x.send(:min_version=, v), x.method(:min_version=).call(v)]
def max_version(x, v) = [x.send(:max_version=, v), x.method(:max_version=).call(v)]
def padding(x, v) = [x.send(:padding=, v), x.method(:padding=).call(v)]
def iv_len(x, v) = [x.send(:iv_len=, v), x.method(:iv_len=).call(v)]
def error(x, v) = [x.send(:error=, v), x.method(:error=).call(v)]

ctx = OpenSSL::SSL::SSLContext.new
cbc = OpenSSL::Cipher.new("aes-128-cbc").encrypt
gcm = OpenSSL::Cipher.new("aes-128-gcm").encrypt
p ctx.send(:verify_mode=, 0), ctx.send(:min_version=, :TLS1_2), ctx.send(:max_version=, "TLS1_3")
p cbc.send(:padding=, 2), gcm.send(:iv_len=, 8.0)
p ctx.method(:verify_mode=).call(0), ctx.method(:min_version=).call(:TLS1_2)
p ctx.method(:max_version=).call("TLS1_3"), cbc.method(:padding=).call(2), gcm.method(:iv_len=).call(8.0)

p verify_mode(Settings.new, 0), verify_mode(ctx, 0), ctx.verify_mode
p min_version(Settings.new, :TLS1_2), min_version(ctx, :TLS1_2), min_version(ctx, nil)
p max_version(Settings.new, "TLS1_3"), max_version(ctx, "TLS1_3"), max_version(ctx, nil)
p padding(Settings.new, 2), padding(cbc, 2)
p iv_len(Settings.new, 8.0), iv_len(gcm, 8.0), gcm.iv_len
p error(Settings.new, 10)

# A StoreContext exists only while a handshake verifies a certificate.
key = OpenSSL::PKey::EC.generate("prime256v1")
cert = OpenSSL::X509::Certificate.new
cert.version = 2
cert.serial = 1
cert.subject = OpenSSL::X509::Name.parse("/CN=setter.example")
cert.issuer = cert.subject
cert.public_key = key
cert.not_before = Time.now - 60
cert.not_after = Time.now + 3600
cert.sign(key, "SHA256")

server = TCPServer.new("127.0.0.1", 0)
thread = Thread.new do
  server_ctx = OpenSSL::SSL::SSLContext.new
  server_ctx.add_certificate(cert, key)
  ssl = OpenSSL::SSL::SSLSocket.new(server.accept, server_ctx)
  ssl.accept
  ssl.close
end
seen = []
client_ctx = OpenSSL::SSL::SSLContext.new
client_ctx.verify_mode = OpenSSL::SSL::VERIFY_PEER
client_ctx.verify_callback = proc do |_ok, store_ctx|
  seen << [store_ctx.send(:error=, 10), error(store_ctx, 10), store_ctx.error]
  true
end
ssl = OpenSSL::SSL::SSLSocket.new(TCPSocket.new("127.0.0.1", server.addr[1]), client_ctx)
ssl.connect
ssl.close
thread.join
p seen.uniq
