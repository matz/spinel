# Socket.ip_address_list returns the addresses of this machine.
require "socket"
list = Socket.ip_address_list
p list.all?(Addrinfo), list.any?(&:ipv4_loopback?)

# The class setting applies to sockets opened after the change.
p BasicSocket.do_not_reverse_lookup
before = UDPSocket.new
begin
  p(BasicSocket.do_not_reverse_lookup = false)
  p Socket.do_not_reverse_lookup, TCPSocket.do_not_reverse_lookup
  after = UDPSocket.new
  p before.do_not_reverse_lookup, after.do_not_reverse_lookup
  p Socket.send(:do_not_reverse_lookup=, nil)
ensure
  BasicSocket.do_not_reverse_lookup = true
  before.close
  after&.close
end
p BasicSocket.do_not_reverse_lookup
