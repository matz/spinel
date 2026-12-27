# Addrinfo#ip_unpack, #ipv6_to_ipv4, #canonname, #getnameinfo, and the sockets
# #bind, #listen, #connect, #connect_to and #connect_from make
require "socket"
require "tmpdir"

def show(label)
  puts "#{label}: #{yield.inspect}"
rescue StandardError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

tcp = Addrinfo.tcp("127.0.0.1", 80)
unix = Addrinfo.unix("none.sock")
show("ip_unpack") { tcp.ip_unpack }
show("ip_unpack v6") { Addrinfo.tcp("::1", 80).ip_unpack }
show("ip_unpack unix") { unix.ip_unpack }

%w[::192.168.1.1 ::ffff:1.2.3.4 ::1 :: fe80::1 1.2.3.4].each do |ip|
  v4 = Addrinfo.tcp(ip, 80).ipv6_to_ipv4
  puts "#{ip}: #{v4 ? [v4.ip_address, v4.ip_port, v4.afamily == Socket::AF_INET, v4.socktype, v4.protocol].inspect : "nil"}"
end
show("unix to v4") { unix.ipv6_to_ipv4 }

show("canonname") { tcp.canonname }
show("canonname asked") { Addrinfo.getaddrinfo("127.0.0.1", 80, :INET, :STREAM, nil, Socket::AI_CANONNAME)[0].canonname }
show("canonname of a name") { Addrinfo.getaddrinfo("localhost", 80, :INET, :STREAM, nil, Socket::AI_CANONNAME)[0].canonname.class }
show("getnameinfo") { tcp.getnameinfo(Socket::NI_NUMERICHOST | Socket::NI_NUMERICSERV) }

any = Addrinfo.tcp("127.0.0.1", 0)
server = any.listen
show("listen") { [server.class, server.local_address.ip_address, server.getsockopt(:SOCKET, :REUSEADDR).bool] }
at = server.local_address
port = at.ip_port

sock = at.connect
show("connect") { [sock.class, sock.remote_address.ip_port == port] }
sock.close
sock = at.connect(timeout: 2)
show("connect timeout") { sock.remote_address.ip_unpack == at.ip_unpack }
sock.write("hi")
sock.close
[["address", any.connect_to(at)], ["host and port", any.connect_to("127.0.0.1", port)],
 ["address, timeout", any.connect_to(at, timeout: 2)], ["host, port, timeout", any.connect_to("127.0.0.1", port, timeout: 1.5)],
 ["from address", at.connect_from(any)], ["from host and port", at.connect_from("127.0.0.1", 0)],
 ["from, timeout", at.connect_from("127.0.0.1", 0, timeout: 2)]].each do |label, s|
  puts "#{label}: #{s.remote_address.ip_port == port} #{s.local_address.ip_address}"
  s.close
end
server.close

bound = any.bind
show("bind") { [bound.class, bound.local_address.ip_address, bound.local_address.ip_port > 0] }
bound.close
udp = Addrinfo.udp("127.0.0.1", 0).bind
show("bind udp") { [udp.class, udp.local_address.socktype == Socket::SOCK_DGRAM] }
udp.close

path = File.join(Dir.tmpdir, "spinel_addrinfo_#{Process.pid}.sock")
us = Addrinfo.unix(path).listen(5)
uc = Addrinfo.unix(path).connect
show("unix") { [us.class, uc.remote_address.unix_path == path] }
uc.close
us.close
File.delete(path)

show("refused") { Addrinfo.tcp("127.0.0.1", 1).connect }
# (the words of the system, and which of ENOTSUP and EOPNOTSUPP, differ by platform)
show("listen udp") { Addrinfo.udp("127.0.0.1", 0).listen rescue [Errno::ENOTSUP, Errno::EOPNOTSUPP].include?($!.class) }
show("bind elsewhere") { Addrinfo.tcp("192.0.2.1", 0).bind rescue [$!.class, $!.message[/ - .*/]] }
show("no address") { any.connect_to }
show("mismatch") { any.connect_to(unix) }
show("one argument") { any.connect_to("127.0.0.1") }
show("bad keyword") { at.connect(tiemout: 1) }
show("bad timeout") { at.connect(timeout: "x") }
show("three arguments") { any.connect_to("127.0.0.1", 1, 2) }
show("two paths") { unix.family_addrinfo("/a", "/b") }
show("path") { unix.family_addrinfo("second").unix_path }
