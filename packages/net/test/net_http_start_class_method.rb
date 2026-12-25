# Net::HTTP.start without a block answers the started session, left open;
# with one it yields the session, closes it and answers the block's value.
require "net/http"

server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]
t = Thread.new do
  2.times do |i|
    c = server.accept
    while (line = c.gets)
      break if line.strip.empty?
    end
    c.write("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nr#{i}")
    c.close
  end
end

http = Net::HTTP.start("127.0.0.1", port)
p http.class, http.started?
p http.get("/").body
http.finish
p http.started?

kept = nil
p(Net::HTTP.start("127.0.0.1", port) { |s| kept = s; [s.started?, s.get("/").body] })
p kept.started?
t.join
server.close
