require "socket"

# Addrinfo.unix(path [, socktype]): SOCK_STREAM unless a type is named
a = Addrinfo.unix("/tmp/x")
p a
p a.unix_path, a.afamily == Socket::AF_UNIX, a.socktype == Socket::SOCK_STREAM, a.unix?, a.ip?
b = Addrinfo.unix("/tmp/y", :DGRAM)
p b
p b.socktype == Socket::SOCK_DGRAM
p Addrinfo.unix("/tmp/z", Socket::SOCK_SEQPACKET)
p Addrinfo.unix("/tmp/w", :STREAM)
p Addrinfo.unix("/tmp/d", "DGRAM")
p Addrinfo.unix("/tmp/n", nil)
p Socket.unpack_sockaddr_un(b.to_sockaddr)

# a relative or empty path shows as CRuby shows it
p Addrinfo.unix("rel")
p Addrinfo.unix("")
p [Addrinfo.unix("/tmp/v")]
