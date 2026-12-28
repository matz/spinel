# spinel: linux -- SO_PASSCRED, which has every message carry a control message
# A file that calls recvmsg is read before the one that requires socket
require_relative "socket_recvmsg_load_order/reader"
require_relative "socket_recvmsg_load_order/lib"
a, b = UNIXSocket.pair
b.setsockopt(:SOCKET, :PASSCRED, true)
a.write("hi")
p control_of(b).class
