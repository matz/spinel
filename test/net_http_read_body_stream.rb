require "net/http"
require "socket"
server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]
t = Thread.new { 2.times { c = server.accept; while (l = c.gets) && l != "\r\n"; end; c.write "HTTP/1.1 200 OK\r\nContent-Length: 200000\r\nConnection: close\r\n\r\n" + "x" * 200_000; c.close rescue nil } }
total = 0
Net::HTTP.start("127.0.0.1", port) { |h| h.request_get("/") { |r| r.read_body { |part| total += part.bytesize } } }
puts total
got = 0
r = Net::HTTP.start("127.0.0.1", port) { |h| h.request_get("/") { |x| x.read_body { |part| got += part.bytesize; break } }; :after }
puts got > 0 && got < 200_000, r
