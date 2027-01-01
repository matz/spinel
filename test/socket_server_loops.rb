# Socket's server methods: each loop hands its block what arrives until the
# block leaves it, and closes the sockets it opened then.
require "socket"
require "tmpdir"

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue SystemCallError, ArgumentError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

def free_port = TCPServer.open("127.0.0.1", 0) { |s| s.addr[1] }

def ask(port, text)
  client = begin
    TCPSocket.new("127.0.0.1", port)
  rescue Errno::ECONNREFUSED
    sleep 0.01
    retry
  end
  client.write(text)
  client.close_write
  client.read
ensure
  client&.close
end

puts "-- accept_loop"
servers = Socket.tcp_server_sockets("127.0.0.1", 0) + Socket.tcp_server_sockets("127.0.0.1", 0)
loop_thread = Thread.new do
  Socket.accept_loop(servers) do |sock, from|
    text = sock.read
    sock.write("#{sock.class} #{from.ip_address} #{text}")
    sock.close
    break :left if text == "stop"
  end
end
servers.each { |s| puts ask(s.local_address.ip_port, "to one of them") }
puts ask(servers[0].local_address.ip_port, "stop")
p loop_thread.value
p servers.map(&:closed?)
servers.each(&:close)
try("no sockets") { Socket.accept_loop([]) { } }

puts "-- tcp_server_sockets, with a block"
kept = nil
p Socket.tcp_server_sockets("127.0.0.1", 0) { |s| kept = s; [s.class, s[0].class, s[0].closed?] }
p kept.map(&:closed?)
try("raising") { Socket.tcp_server_sockets("127.0.0.1", 0) { |s| kept = s; raise ArgumentError, "out" } }
p kept.map(&:closed?)

puts "-- tcp_server_loop"
port = free_port
loop_thread = Thread.new do
  Socket.tcp_server_loop("127.0.0.1", port) do |sock, _from|
    text = sock.read
    sock.write(text.reverse)
    sock.close
    break text.size if text == "stop"
  end
end
puts ask(port, "first"), ask(port, "stop")
p loop_thread.value
p (TCPSocket.new("127.0.0.1", port) rescue $!.class)

puts "-- unix_server_socket"
Dir.mktmpdir do |dir|
  path = "#{dir}/s"
  server = Socket.unix_server_socket(path)
  p server.class, server.local_address.unix_path == path
  server.close
  p File.socket?(path)
  p Socket.unix_server_socket(path) { |s| [s.closed?, File.socket?(path)] }
  p File.exist?(path)
  File.write(path, "a file")
  p (Socket.unix_server_socket(path) rescue $!.class)

  puts "-- unix_server_loop"
  path = "#{dir}/loop"
  loop_thread = Thread.new do
    Socket.unix_server_loop(path) do |sock, from|
      sock.write("#{from.unix?} #{sock.gets}")
      sock.close
      break :left
    end
  end
  begin
    UNIXSocket.open(path) do |s|
      s.puts "hello"
      puts s.read
    end
  rescue Errno::ENOENT, Errno::ECONNREFUSED
    # (the server has not made its socket, or does not listen on it yet)
    sleep 0.01
    retry
  end
  p loop_thread.value, File.exist?(path)
end

puts "-- accept_loop on a TCPServer and a UNIXServer"
Dir.mktmpdir do |dir|
  path = "#{dir}/accept"
  servers = [TCPServer.new("127.0.0.1", 0), UNIXServer.new(path)]
  port = servers[0].addr[1]
  2.times do |i|
    client = i == 0 ? TCPSocket.new("127.0.0.1", port) : UNIXSocket.new(path)
    Socket.accept_loop(servers) do |sock, from|
      p sock.class, from
      sock.close
      break
    end
    client.close
  end
  servers.each(&:close)
end

puts "-- udp_server_sockets"
p Socket.udp_server_sockets("127.0.0.1", 0) { |s| s.map { |u| [u.class, u.local_address.ip_address, u.closed?] } }
sockets = Socket.udp_server_sockets(0)
p sockets.map { |s| s.local_address.ip_port }.uniq.size
p sockets.any? { |s| s.local_address.ip_address == "127.0.0.1" }
p sockets.none? { |s| s.local_address.ip_address == "0.0.0.0" }
sockets.each(&:close)
taken = UDPSocket.new
taken.bind("127.0.0.1", 0)
p (Socket.udp_server_sockets("127.0.0.1", taken.addr[1]) rescue $!.class)

puts "-- udp_server_loop_on"
sockets = %w[127.0.0.1 127.0.0.1].map { |host| Socket.udp_server_sockets(host, 0)[0] }
loop_thread = Thread.new do
  count = 0
  Socket.udp_server_loop_on(sockets) do |msg, source|
    puts "#{msg} from #{source.remote_address.ip_address} to #{source.local_address.ip_address}"
    puts source.inspect.gsub(/:\d+/, ":PORT")
    source.reply("re: #{msg}")
    break source.class if (count += 1) == 2
  end
end
sockets.each_with_index do |s, i|
  client = UDPSocket.new
  client.connect("127.0.0.1", s.local_address.ip_port)
  client.send("message #{i}", 0)
  puts client.recv(100)
end
p loop_thread.value

puts "-- udp_server_recv"
client = UDPSocket.new
client.connect("127.0.0.1", sockets[1].local_address.ip_port)
client.send("alone", 0)
sockets[1].wait_readable(5)
got = []
Socket.udp_server_recv(sockets) { |msg, source| got << [msg, source.remote_address.ip_port == client.addr[1]] }
p got
sockets.each(&:close)

puts "-- udp_server_loop"
port = UDPSocket.open { |u| u.bind("127.0.0.1", 0); u.addr[1] }
loop_thread = Thread.new { Socket.udp_server_loop("127.0.0.1", port) { |msg, source| source.reply(msg.upcase); break msg } }
client = UDPSocket.new
client.connect("127.0.0.1", port)
answer = nil
until answer
  begin
    client.send("again", 0)
    answer = client.recv(100) if client.wait_readable(0.05)
  rescue Errno::ECONNREFUSED
    sleep 0.01
  end
end
p answer, loop_thread.value
