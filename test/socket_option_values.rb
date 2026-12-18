# spinel: int64
# Socket::Option: the constructors, the int/bool/linger/data readers, inspect
# by symbolic names, and the class checks, as CRuby's option.c answers them
require 'socket'
p Socket::Option.bool(:INET6, :TCP, :NODELAY, true)
p Socket::Option.int(:INET, :IP, :TTL, 4)
p Socket::Option.int(:UNIX, :SOCKET, :RCVBUF, 4)
p Socket::Option.new(:INET, :SOCKET, :KEEPALIVE, "ab")
p Socket::Option.new(:INET, 99, 7, "abcd")
p Socket::Option.new(:INET, :SOCKET, 999, "abcd")
p Socket::Option.linger(true, 3)
p Socket::Option.linger(nil, 0)
p Socket::Option.new(:INET, :SOCKET, :LINGER, "")
p Socket::Option.int(:INET, :SOCKET, :TYPE, 1)
p Socket::Option.int(:INET, :IPV6, :V6ONLY, 1)
p Socket::Option.int(:INET, 255, 1, 3)
p Socket::Option.int("INET", "SOCKET", "KEEPALIVE", 3)
p Socket::Option.new(Socket::AF_INET, Socket::SOL_SOCKET, Socket::SO_KEEPALIVE, [1].pack("i")).bool
o = Socket::Option.int(:INET, :SOCKET, :KEEPALIVE, 5)
p o.data.encoding, o.to_s
p Socket::Option.new(:INET, :SOCKET, :KEEPALIVE, "\x01").bool
begin; Socket::Option.new(:INET, :SOCKET, :KEEPALIVE, "ab").int; rescue => e; p e; end
begin; Socket::Option.new(:INET, :SOCKET, :KEEPALIVE, "ab").bool; rescue => e; p e; end
begin; Socket::Option.int(:INET, :SOCKET, :KEEPALIVE, 1).linger; rescue => e; p e; end
begin; Socket::Option.new(:INET2, :SOCKET, :KEEPALIVE, "ab"); rescue => e; p e; end
begin; Socket::Option.new(:INET, :CATS, :KEEPALIVE, "ab"); rescue => e; p e; end
begin; Socket::Option.new(:INET, :SOCKET, :CATS, "ab"); rescue => e; p e; end
begin; Socket::Option.new(:INET, :SOCKET, :LINGER, "").linger; rescue => e; p e; end
p Socket::Option.linger(nil,0).linger, Socket::Option.linger(5,2).linger, Socket::Option.linger(1, 10).linger
s = TCPServer.new("127.0.0.1", 0)
p s.getsockopt(:SOCKET, :LINGER), s.getsockopt(:SOCKET, :REUSEADDR).bool, s.getsockopt(:SOCKET, :TYPE)
x = "#{o}"; p x
a = Addrinfo.tcp("127.0.0.1", 80)
p a.instance_of?(Addrinfo), a.is_a?(Addrinfo)
o = Socket::Option.int(:INET, :SOCKET, :KEEPALIVE, 5)
p o.class
p o.instance_of?(Socket::Option)
p o.is_a?(Socket::Option), o.kind_of?(Object)
p o.is_a?(String), o.instance_of?(Object), o.kind_of?(Kernel)
p a.kind_of?(Object), a.instance_of?(Object), a.is_a?(String)

# integers past a C int raise RangeError, as CRuby's NUM2INT
begin; Socket::Option.int(0, 1, 0, 4294967296); rescue => e; p e; end
begin; Socket::Option.int(0, 1, 0, -4294967296); rescue => e; p e; end
begin; Socket::Option.linger(4294967296, 1); rescue => e; p e; end
begin; Socket::Option.linger(1, 4294967296); rescue => e; p e; end
p Socket::Option.int(0, 1, 0, -2147483648).int
