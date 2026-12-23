# Net::HTTP.get and .get_response by host, path and port, a body handed to
# #request, a request's unset body, the inspects, and #reading_body.
require "net/http"
require "stringio"

server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]
t = Thread.new do
  7.times do
    c = server.accept
    head = c.gets("\r\n\r\n")
    n = head[/^content-length: (\d+)/i, 1].to_i
    body = n > 0 ? c.read(n) : ""
    out = "#{head.split.first(2).join(" ")} #{head[/^x-a: (.*?)\r/i, 1].inspect} [#{body}]"
    c.write("HTTP/1.1 200 OK\r\nContent-Length: #{out.bytesize}\r\nConnection: close\r\n\r\n#{out}")
    c.close
  end
end

puts Net::HTTP.get("127.0.0.1", "/a?b=1", port)
puts Net::HTTP.get_response("127.0.0.1", "/c", port).body
puts Net::HTTP.get(URI("http://127.0.0.1:#{port}/d"), { "X-A" => "1" })
r = Net::HTTP.get_response("127.0.0.1", "/e", port) { |res| p res.inspect; res.read_body { |s| p s } }
p r.inspect

http = Net::HTTP.new("127.0.0.1", port)
p http.inspect.sub(port.to_s, "PORT")
puts http.request(Net::HTTP::Post.new("/f"), "x=1").body
puts http.request(Net::HTTP::Post.new("/g")).body
http.start
p http.inspect.sub(port.to_s, "PORT")
req = Net::HTTP::Put.new("/h")
p req.body
req.body = "set"
begin
  http.request(req, "given")
rescue ArgumentError => e
  p e.message
end
puts http.request(req).body
http.finish
t.join
server.close

req = Net::HTTP::Post.new("/i")
p req, req.body
req.body = "b"
req.body_stream = StringIO.new("s")
p req.body
p Net::HTTPGenericRequest.new("BLA", true, true, "/")

def unread(klass = Net::HTTPOK, code = "200") = klass.new("1.1", code, "msg")
def sock(s) = Net::BufferedIO.new(StringIO.new(s))

res = unread
p res.inspect
v = res.reading_body(sock("to the end"), true) { p res.inspect }
p v, res.body, res.inspect
res = unread
res["content-length"] = "4"
p res.reading_body(sock("four and more"), true) {}
res = unread
res["transfer-encoding"] = "chunked"
p res.reading_body(sock("3\r\nabc\r\n2\r\nde\r\n0\r\n\r\n"), true) {}
p unread.reading_body(sock("unread"), false) {}
p unread(Net::HTTPNoContent, "204").reading_body(sock("unread"), true) {}
res = unread
res.reading_body(sock("in pieces"), true) { res.read_body { |s| p s } }
begin
  unread.body
rescue IOError => e
  p e.message
end

p Net::HTTP.is_version_1_1?, Net::HTTP.is_version_1_2?
p Net::HTTP.method(:is_version_1_1?) == Net::HTTP.method(:version_1_1?)
p Net::HTTP.method(:is_version_1_2?) == Net::HTTP.method(:version_1_2?)
