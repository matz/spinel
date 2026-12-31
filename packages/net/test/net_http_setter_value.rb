# Net::HTTP#proxy_from_env= gives its argument, as CRuby's does, when it is
# called with send or through a Method.
# spinel: share
require "net/http"

# Has the same writer, so a call on either class finds its method at run time.
class Settings
  def proxy_from_env=(v); @proxy_from_env = v; end
end

def proxy_from_env(x, v) = [x.send(:proxy_from_env=, v), x.method(:proxy_from_env=).call(v)]

http = Net::HTTP.new("example.com")
p http.send(:proxy_from_env=, true), http.method(:proxy_from_env=).call(true)
p proxy_from_env(Settings.new, true), proxy_from_env(http, true), http.proxy_from_env?
p proxy_from_env(http, nil), http.proxy_from_env?
