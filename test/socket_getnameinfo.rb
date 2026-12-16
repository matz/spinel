# spinel: int64
# Socket.getnameinfo of a packed sockaddr, an address array and an Addrinfo,
# Addrinfo#inspect_sockaddr, and a UNIX path with a NUL kept whole
require 'socket'
p Socket.getnameinfo(Socket.sockaddr_in(3333,"127.0.0.1"), Socket::NI_NUMERICHOST|Socket::NI_NUMERICSERV)
p Socket.getnameinfo(["AF_INET", 3333, "127.0.0.1"], Socket::NI_NUMERICHOST|Socket::NI_NUMERICSERV)
p Socket.getnameinfo(["AF_INET", 3333, "foo", "127.0.0.1"], Socket::NI_NUMERICHOST|Socket::NI_NUMERICSERV)
p Socket.getnameinfo(["AF_INET6", 21, "::1"], Socket::NI_NUMERICHOST)
p Socket.getnameinfo([2, 21, "127.0.0.1"], Socket::NI_NUMERICHOST)
p Socket.getnameinfo(Addrinfo.tcp("127.0.0.1", 21), Socket::NI_NUMERICHOST)
begin; Socket.getnameinfo(["AF_INET"]); rescue => e; p e; end
begin; Socket.getnameinfo(["AF_UNIX", 80, "0.0.0.0"]); rescue => e; p e.class, e.error_code.is_a?(Integer); end
p Addrinfo.tcp("127.0.0.1", 80).inspect_sockaddr, Addrinfo.tcp("::1", 80).inspect_sockaddr, Addrinfo.tcp("::1", 0).inspect_sockaddr
p Addrinfo.unix("/foo/bar").inspect_sockaddr, Addrinfo.unix("foo").inspect_sockaddr, Addrinfo.unix("\0ab").inspect_sockaddr, Addrinfo.unix("").inspect_sockaddr
p Addrinfo.unix("\0ab"), Addrinfo.tcp("127.0.0.1", 80), Addrinfo.unix("foo")

# a port past a C int is CRuby's RangeError, not another port
begin; Addrinfo.getaddrinfo("127.0.0.1", 4294967376, :INET, :STREAM); rescue => e; p e; end
begin; Addrinfo.tcp("127.0.0.1", 4294967376); rescue => e; p e; end
p Socket.getnameinfo(["AF_INET", "3333", "127.0.0.1"], Socket::NI_NUMERICHOST|Socket::NI_NUMERICSERV)
