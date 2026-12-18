# Net::HTTPHeader is a module, as CRuby's: a program's own class includes
# it after initialize_http_header, and HTTPGenericRequest and HTTPResponse
# read their headers through it. Names are case-insensitive, values keep
# their order, each_capitalized gives the wire spelling, and the Range,
# Content-Length, Content-Range and Content-Type helpers parse as CRuby's.
require "net/http"

class Headers
  include Net::HTTPHeader
  attr_accessor :body

  def initialize(h = {})
    initialize_http_header(h)
  end
end

h = Headers.new("x-one" => " 1 ", "X-Two" => "2")
p h["X-ONE"], h["x-two"], h.size, h.length
h["Accept"] = %w[a b]
p h["accept"], h.get_fields("Accept")
h.add_field("accept", "c")
p h.get_fields("ACCEPT")
p h.key?("Accept"), h.key?("nope")
h["x-one"] = nil
p h.key?("x-one")
p h.delete("x-two"), h.delete("x-two")
p h.fetch("accept"), h.fetch("nope", "dflt"), h.fetch("nope") { |k| "blk #{k}" }
begin
  h.fetch("nope")
rescue KeyError => e
  p e.message
end
h["my-custom-header"] = "v"
names = []
h.each_capitalized_name { |n| names << n }
p names
h.each_capitalized { |k, v| print k, "=", v, ";" }
puts
h.canonical_each { |k, v| print k, ";" }
puts
h.each_header { |k, v| print k, "=", v, ";" }
puts
p h.each_header.to_a, h.each_name.to_a, h.each_value.to_a
p h.to_hash
begin
  h["x"] = "a\r\nb"
rescue ArgumentError => e
  p e.message
end
begin
  Headers.new("x" => "a\nb")
rescue ArgumentError => e
  p e.message
end

r = Headers.new
r.set_range(10..200); p r["Range"], r.range
r.set_range(1...5); p r["Range"]
r.set_range(-5..-1); p r["Range"]
r.set_range(1..-1); p r["Range"]
r.set_range(10); p r["Range"]
r.set_range(-10); p r["Range"]
p r.set_range(5, 10), r["Range"]
r.range = 0..9; p r.range
r["Range"] = "bytes=0-1,5-"; p r.range
r.set_range(nil); p r["Range"]
begin
  r["Range"] = "items=1-2"; r.range
rescue Net::HTTPHeaderSyntaxError => e
  p e.message
end

c = Headers.new
p c.content_length
c.content_length = 42; p c["content-length"], c.content_length
c["Content-Length"] = "x"
begin
  c.content_length
rescue Net::HTTPHeaderSyntaxError => e
  p e.message
end
c["Content-Range"] = "bytes 0-499/1234"
p c.content_range, c.range_length
c.set_content_type("text/html", "charset" => "utf-8")
p c["Content-Type"], c.content_type, c.main_type, c.sub_type, c.type_params
c.content_type = "application/json"; p c.content_type
p c.chunked?
c["Transfer-Encoding"] = "gzip, chunked"; p c.chunked?
c["Connection"] = "keep-alive"; p c.connection_keep_alive?, c.connection_close?
c["Connection"] = "close"; p c.connection_close?
c.basic_auth("user", "pass"); p c["Authorization"]
c.proxy_basic_auth("u", "p"); p c["proxy-authorization"]
c.set_form_data({ "a" => "1", "b" => "x y" }); p c.body, c.content_type
c.set_form_data({ "a" => "1", "b" => "2" }, ";"); p c.body

# the request and the response share it
req = Net::HTTP::Get.new("/", "x-a" => "1")
p req.is_a?(Net::HTTPHeader), req["X-A"]
req.each_capitalized { |k, v| print k, ";" }
puts
res = Net::HTTPOK.new("1.1", "200", "OK")
p res.is_a?(Net::HTTPHeader)
res.add_field("Set-Cookie", "a=1")
res.add_field("set-cookie", "b=2")
p res["Set-Cookie"], res.get_fields("set-cookie"), res.to_hash
