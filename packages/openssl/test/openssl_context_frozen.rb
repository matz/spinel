# SSLContext#setup and SSLSocket.new freeze the context: frozen? is true, a
# second setup returns nil, and the writers, set_params and add_certificate
# raise FrozenError before they read their argument. SSLServer.new leaves the
# context as it was.
require "openssl"
require "socket"
def try(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue Exception => e
  puts "#{label}: #{e.class}: #{e.message.sub(/: #<.*/m, "")}"
end
ctx = OpenSSL::SSL::SSLContext.new
puts ctx.frozen?
try("setup1") { ctx.setup }
puts ctx.frozen?
try("setup2") { ctx.setup }
try("verify_mode=") { ctx.verify_mode = OpenSSL::SSL::VERIFY_NONE }
try("verify_hostname=") { ctx.verify_hostname = false }
try("cert_store=") { ctx.cert_store = OpenSSL::X509::Store.new }
try("cert=") { ctx.cert = nil }
try("key=") { ctx.key = nil }
try("extra_chain_cert=") { ctx.extra_chain_cert = nil }
try("alpn_protocols=") { ctx.alpn_protocols = ["h2"] }
try("alpn_select_cb=") { ctx.alpn_select_cb = proc { |x| x.first } }
try("servername_cb=") { ctx.servername_cb = nil }
try("min_version=") { ctx.min_version = OpenSSL::SSL::TLS1_2_VERSION }
try("max_version=") { ctx.max_version = OpenSSL::SSL::TLS1_3_VERSION }
try("min_version= bad") { ctx.min_version = :nope }
try("set_params") { ctx.set_params }
try("set_params h") { ctx.set_params(verify_mode: 0) }
key = OpenSSL::PKey::EC.generate("prime256v1")
try("add_certificate") { ctx.add_certificate(nil, OpenSSL::PKey::EC.new(key.public_to_der)) }
r, w = Socket.pair(:UNIX, :STREAM)
c2 = OpenSSL::SSL::SSLContext.new
s = OpenSSL::SSL::SSLSocket.new(r, c2)
puts "after SSLSocket.new: #{c2.frozen?} same=#{s.context.equal?(c2)}"
s3 = OpenSSL::SSL::SSLSocket.new(w)
puts "default ctx frozen: #{s3.context.frozen?}"
try("socket ctx setter") { s3.context.verify_mode = 0 }
try("second socket same ctx") { OpenSSL::SSL::SSLSocket.new(w, c2).context.equal?(c2) }
tcp = TCPServer.new("127.0.0.1", 0)
c4 = OpenSSL::SSL::SSLContext.new
try("SSLServer.new") { srv = OpenSSL::SSL::SSLServer.new(tcp, c4); [c4.frozen?, srv.class] }
c5 = OpenSSL::SSL::SSLContext.new
c5.freeze
try("hand-frozen setup") { c5.setup }
try("hand-frozen socket") { OpenSSL::SSL::SSLSocket.new(r, c5).class }
