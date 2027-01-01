# spinel: linux -- macOS has no route from an unconnected UDP socket to 0.0.0.0 or 255.255.255.255
# UDPSocket#send to the wildcard and the broadcast host, "" and "<broadcast>".
require "socket"

receiver = UDPSocket.new
receiver.bind("127.0.0.1", 0)
to = receiver.addr[1]
sender = UDPSocket.new
["", "<any>"].each do |host|
  sender.send("x", 0, host, to)
  p receiver.recvfrom(1)[0]
end
begin
  sender.send("x", 0, "<broadcast>", to)
rescue Errno::EACCES => e
  puts e.message.sub(to.to_s, "PORT")
end
