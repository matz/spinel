# spinel: linux -- IP_PKTINFO control messages, which only Linux builds and decodes here
# Control messages through #sendmsg and #recvmsg: passed descriptors, a TTL, a timestamp
require "socket"
s, r = UNIXSocket.pair
rd, wr = IO.pipe
s.sendmsg("fd", 0, nil, Socket::AncillaryData.unix_rights(wr, s))
msg, from, flags, *ctl = r.recvmsg(scm_rights: true)
p msg, ctl.size, ctl[0].class, ctl[0].cmsg_is?(:SOCKET, :RIGHTS), ctl[0].data.bytesize
ios = ctl[0].unix_rights
p ios.map(&:class), ios.frozen?, ios.map { |i| i.close_on_exec? }
ios[0].write "through"; ios[0].close; wr.close
p rd.read
ios[1].close
s.sendmsg("no", 0, nil, [:SOCKET, :RIGHTS, [rd.fileno].pack("i")])
m = r.recvmsg
p m[0], m.size, m[3].unix_rights, m[3].level == Socket::SOL_SOCKET
s.sendmsg("none")
p r.recvmsg.size
x = UDPSocket.new; x.bind("127.0.0.1", 0)
x.setsockopt(:IP, :RECVTTL, 1); x.setsockopt(:SOCKET, :TIMESTAMP, 1); x.setsockopt(:IP, :PKTINFO, 1)
y = UDPSocket.new; y.connect("127.0.0.1", x.addr[1])
y.sendmsg("ttl", 0, nil, Socket::AncillaryData.int(:INET, :IP, :TTL, 9))
q = x.recvmsg_nonblock
p q[0]; q.drop(3).each { |c| puts c.inspect.sub(/\d+-\d+-\d+ \d+:\d+:\d+\.\d+/, "T"); p (Time.now - c.timestamp).abs < 60 if c.cmsg_is?(:SOCKET, :TIMESTAMP) }
def t; yield; rescue => e; puts "#{e.class}: #{e.message}"; end
t { s.sendmsg("x", 0, nil, [1, 2]) }
t { s.sendmsg("x", 0, nil, 5) }
t { s.sendmsg("x", 0, nil, [:IP, :TTL, ""]) }
p x.recvmsg_nonblock(exception: false)
# a peek passes descriptors of its own and leaves the message, with and without lengths given
d, g = UNIXSocket.pair(:DGRAM)
rd, wr = IO.pipe
d.sendmsg("peek", 0, nil, Socket::AncillaryData.unix_rights(wr))
[[nil, Socket::MSG_PEEK], [100, Socket::MSG_PEEK, 100], [nil, 0]].each do |args|
  m = g.recvmsg(*args, scm_rights: true)
  ios = m[3].unix_rights
  p m[0], ios.map(&:class)
  ios[0].write "."; ios[0].close
end
wr.close
p rd.read
