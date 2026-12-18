# Addrinfo's readers of one family raise SocketError on an address of
# another: ip_address and ip_port on a UNIX one, unix_path on an IP one.
require "socket"
u = Addrinfo.unix("/tmp/sock")
t = Addrinfo.tcp("127.0.0.1", 80)
p((u.ip_address rescue [$!.class, $!.message]))
p((u.ip_port rescue [$!.class, $!.message]))
p((t.unix_path rescue [$!.class, $!.message]))
p u.unix_path, t.ip_address, t.ip_port
