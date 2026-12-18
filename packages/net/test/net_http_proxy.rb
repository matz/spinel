# Net::HTTP through a proxy: Net::HTTP.Proxy's classes, the positional
# p_addr arguments and http_proxy in the environment. The proxy is a server
# in this same program that records what it is sent and answers itself, so
# nothing reaches the network: the hosts asked for are never connected to.
# Every line is diffed against CRuby's own net/http.
require "net/http"

%w[http_proxy HTTP_PROXY https_proxy HTTPS_PROXY no_proxy NO_PROXY].each { |k| ENV.delete(k) }

# The classes Proxy makes, each with its own settings.
a = Net::HTTP.Proxy("proxy-a.example", 3128, "alice", "secret")
b = Net::HTTP.Proxy("proxy-b.example")
p a < Net::HTTP, b < Net::HTTP, a == b
p Net::HTTP.Proxy(nil) == Net::HTTP
p [Net::HTTP.proxy_class?, a.proxy_class?, b.proxy_class?]
p [a.proxy_address, a.proxy_port, a.proxy_user, a.proxy_pass]
p [b.proxy_address, b.proxy_port, b.proxy_user, b.proxy_pass]
p [Net::HTTP.proxy_address, Net::HTTP.proxy_port]
h = a.new("example.com", 8080)
p [h.proxy?, h.proxy_address, h.proxy_port, h.proxy_user, h.proxy_pass, h.proxyaddr, h.proxyport]
p [b.new("example.com").proxy?, Net::HTTP.new("example.com").proxy?]
# p_no_proxy: a host it names is reached directly.
p Net::HTTP.new("internal.example", 80, "proxy.example", 8080, nil, nil, "internal.example").proxy?
p Net::HTTP.new("other.example", 80, "proxy.example", 8080, nil, nil, "internal.example").proxy?

proxy = TCPServer.new("127.0.0.1", 0)
port = proxy.addr[1]

t = Thread.new do
  seen = []
  4.times do
    c = proxy.accept
    line = c.gets.to_s.strip
    fields = []
    while (l = c.gets)
      l = l.strip
      break if l.empty?
      name = l.split(":", 2)[0].downcase
      fields << l if %w[host proxy-authorization connection].include?(name)
    end
    seen << "#{line} | #{fields.sort.join(" | ")}"
    if line.start_with?("CONNECT")
      c.write("HTTP/1.1 407 Proxy Authentication Required\r\nContent-Length: 0\r\n\r\n")
    else
      body = "via proxy: #{line.split(" ")[1]}"
      c.write("HTTP/1.1 200 OK\r\nContent-Length: #{body.bytesize}\r\nConnection: close\r\n\r\n#{body}")
    end
    c.close
  end
  seen
end

# A Proxy class: the absolute URI on the request line, credentials on it.
klass = Net::HTTP.Proxy("127.0.0.1", port, "alice", "s3cret")
res = klass.start("10.255.255.1", 8080) { |http| http.get("/a?x=1") }
p [res.code, res.body]

# The positional arguments of new, without credentials; the default port.
http = Net::HTTP.new("10.255.255.1", 80, "127.0.0.1", port)
p http.request(Net::HTTP::Get.new("/b")).body

# http_proxy in the environment, its userinfo unescaped.
ENV["http_proxy"] = "http://bob%40home:pa%3Ass@127.0.0.1:#{port}"
http = Net::HTTP.new("10.255.255.1", 80)
p [http.proxy_from_env?, http.proxy?, http.proxy_address, http.proxy_port == port, http.proxy_user, http.proxy_pass]
p Net::HTTP.get(URI("http://10.255.255.1/c"))
ENV["no_proxy"] = "10.255.255.1"
p Net::HTTP.new("10.255.255.1", 80).proxy?
ENV.delete("no_proxy")
ENV.delete("http_proxy")

# https asks the proxy for a tunnel, with the credentials on CONNECT and
# not on the request; a proxy that refuses raises its answer's error.
http = Net::HTTP.new("10.255.255.1", 443, "127.0.0.1", port, "carol", "pw")
http.use_ssl = true
begin
  http.start { |s| s.get("/d") }
  puts "WRONG: no error"
rescue Net::HTTPClientException => e
  p [e.class, e.message, e.response.code]
end

t.value.each { |l| puts l }
proxy.close
