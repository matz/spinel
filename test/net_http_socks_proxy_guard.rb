# faraday-net_http asks Net::HTTP.respond_to?(:socks_proxy), which only the socksify gem
# defines, before it calls socks_proxy on Class.new(Net::HTTP); a module with a class
# method_missing (Faraday's) is in the program.
module F
  class << self
    def respond_to_missing?(s, p = false) = s == :zz || super

    private

    def method_missing(n, *a, &b) = n == :zz ? 1 : super
  end
end
require "net/http"
require "uri"
class Adapter
  def socks_proxy?(proxy)
    proxy && proxy[:uri].scheme == "socks"
  end

  def socks_proxy_class(proxy)
    raise "SOCKS proxy support requires the socksify gem ~> 1.8" unless Net::HTTP.respond_to?(:socks_proxy)

    Class.new(Net::HTTP).socks_proxy(proxy[:uri].hostname, proxy[:uri].port,
                                     username: proxy[:user],
                                     password: proxy[:password])
  end

  def net_http_class(proxy)
    if socks_proxy?(proxy)
      socks_proxy_class(proxy)
    else
      Net::HTTP
    end
  end
end
a = Adapter.new
p a.net_http_class(nil)
p a.net_http_class({ uri: URI("http://p:8080") })
begin
  a.net_http_class({ uri: URI("socks://localhost:1080"), user: "u", password: "pw" })
rescue => e
  p e.class, e.message
end
p F.respond_to?(:zz)
