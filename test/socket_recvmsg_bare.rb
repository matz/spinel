# spinel: linux -- SO_PASSCRED, which has every message carry a control message
# recvmsg and sendmsg called with no receiver, in a socket class's own methods
require "socket"
class BasicSocket
  def take_all = recvmsg
  def take_now = recvmsg_nonblock
  def put(s, *c) = sendmsg(s, 0, nil, *c)
end
a, b = UNIXSocket.pair
b.setsockopt(:SOCKET, :PASSCRED, true)
p a.put("hi")
r = b.take_all
p r[0], r[3].class, r[3].cmsg_is?(:SOCKET, :CREDENTIALS)
p a.put("yo", Socket::AncillaryData.unix_rights(STDOUT))
r = b.take_now
p r[0], r[3..].map { |c| c.class }.uniq
[a, b].each { |s| s.close }
