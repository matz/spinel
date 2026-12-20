require "open-uri"
require "socket"

server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]

srv = Thread.new do
  loop do
    sock = begin
      server.accept
    rescue IOError, Errno::EBADF, Errno::EINVAL
      break
    end
    req_line = sock.gets
    headers = {}
    while (line = sock.gets)
      line = line.strip
      break if line.empty?
      idx = line.index(":")
      headers[line[0, idx].downcase] = line[(idx + 1)..-1].strip if idx
    end
    path = req_line.split(" ")[1]
    case path
    when "/hello"
      body = "hello #{headers["x-test"]}"
      sock.write("HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=UTF-8\r\nContent-Length: #{body.bytesize}\r\nConnection: close\r\n\r\n#{body}")
    when "/redir"
      sock.write("HTTP/1.1 302 Found\r\nLocation: /final\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")
    when "/final"
      body = "arrived"
      sock.write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Length: #{body.bytesize}\r\nConnection: close\r\n\r\n#{body}")
    when "/loop"
      sock.write("HTTP/1.1 302 Found\r\nLocation: /loop\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")
    when "/missing"
      body = "nope"
      sock.write("HTTP/1.1 404 Not Found\r\nContent-Length: #{body.bytesize}\r\nConnection: close\r\n\r\n#{body}")
    end
    sock.close
  end
end

URI.open("http://127.0.0.1:#{port}/hello", "X-Test" => "world") do |io|
  p [:hello, io.read, io.status, io.content_type, io.charset, io.base_uri.path]
end

body = URI.parse("http://127.0.0.1:#{port}/redir").read
p [:redir, body, body.status, body.content_type, body.charset, body.base_uri.path]

begin
  URI.open("http://127.0.0.1:#{port}/redir", redirect: false)
rescue OpenURI::HTTPRedirect => e
  p [:no_redir, e.class, e.uri.path]
end

begin
  URI.open("http://127.0.0.1:#{port}/loop")
rescue RuntimeError => e
  p [:loop, e.message.start_with?("HTTP redirection loop")]
end

begin
  URI.open("http://127.0.0.1:#{port}/missing")
rescue OpenURI::HTTPError => e
  p [:missing, e.class, e.message, e.io.read]
end

p [:local, URI.open("/dev/null") { |f| f.read }]

server.close
srv.join
