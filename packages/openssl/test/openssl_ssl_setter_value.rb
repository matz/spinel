# OpenSSL::SSL::SSLContext#options=, #ssl_version= and SSLSocket#hostname=
# match CRuby's return values when called with send or through a Method.
# spinel: share
require "openssl"
require "socket"

# Has the same writers, so a call on either class finds its method at run time.
class Settings
  def options=(v); @options = v; end
  def ssl_version=(v); @ssl_version = v; end
  def hostname=(v); @hostname = v; end
end

class HostName
  def initialize(s) = @s = s
  def to_str = @s
end

def set_options(x, v) = [x.send(:options=, v), x.method(:options=).call(v)]
def set_ssl_version(x, v) = [x.send(:ssl_version=, v), x.method(:ssl_version=).call(v)]
def set_hostname(x, v) = [x.send(:hostname=, v), x.method(:hostname=).call(v)]

ctx = OpenSSL::SSL::SSLContext.new
p ctx.send(:options=, nil).equal?(ctx)
p ctx.method(:options=).call(1.9).equal?(ctx), ctx.options
o_set = Settings.new
p set_options(o_set, 2)
r1, r2 = set_options(ctx, 2)
p [r1.equal?(ctx), r2.equal?(ctx)], ctx.options

p ctx.send(:ssl_version=, :SSLv23), ctx.method(:ssl_version=).call(:TLSv1_2)
p ctx.send(:ssl_version=, "TLSv1_2_client"), ctx.method(:ssl_version=).call("SSLv23_server")
p set_ssl_version(Settings.new, :TLSv1_2)
p set_ssl_version(ctx, :TLSv1_2)
p set_ssl_version(ctx, "TLSv1_2_client")

r, w = Socket.pair(:UNIX, :STREAM, 0)
ssl = OpenSSL::SSL::SSLSocket.new(r)
name = "example.com"
h1 = ssl.send(:hostname=, name)
h2 = ssl.method(:hostname=).call(name)
p h1, h1.equal?(name), h2, h2.equal?(name)
ts = HostName.new("sub.example.com")
h3 = ssl.send(:hostname=, ts)
h4 = ssl.method(:hostname=).call(ts)
p h3, h3.class, h4, h4.class, ssl.hostname
p ssl.send(:hostname=, nil), ssl.method(:hostname=).call(nil), ssl.hostname
p set_hostname(Settings.new, name)
p set_hostname(ssl, ts), set_hostname(ssl, nil)

# Direct assignment still gives the right-hand side.
p (ctx.options = 1.9), (ctx.ssl_version = :TLSv1_2), (ssl.hostname = ts).equal?(ts)
r.close
w.close
