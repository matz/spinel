# The WebDAV request classes (Propfind, Proppatch, Mkcol, Copy, Move,
# Lock, Unlock) with the body flags CRuby gives them, and the class
# methods CRuby keeps for compatibility: version_1_2, the default ports,
# newobj, and no proxy (proxy_class?, proxy?).
require "net/http"

[Net::HTTP::Propfind, Net::HTTP::Proppatch, Net::HTTP::Mkcol, Net::HTTP::Copy,
 Net::HTTP::Move, Net::HTTP::Lock, Net::HTTP::Unlock].each do |k|
  r = k.new("/dav")
  p [r.method, r.path, r.is_a?(Net::HTTPRequest), r.request_body_permitted?, r.response_body_permitted?]
end
p Net::HTTP.version_1_2, Net::HTTP.version_1_2?, Net::HTTP.version_1_1?
p Net::HTTP.is_version_1_2?, Net::HTTP.is_version_1_1?
p Net::HTTP.default_port, Net::HTTP.http_default_port, Net::HTTP.https_default_port
n = Net::HTTP.newobj("localhost")
p n.class, n.address, n.port, n.started?
n = Net::HTTP.newobj("localhost", 3333)
p n.port
p Net::HTTP.proxy_class?, Net::HTTP.proxy_address, n.proxy?, n.proxy_address, n.proxy_port
res = Net::HTTPOK.new("1.1", "200", "OK")
p res.response.equal?(res)
