# spinel: linux -- only Linux has abstract UNIX socket names
# recvfrom_nonblock and recvfrom: a sender bound to an abstract name keeps its bytes
require "socket"
require "tmpdir"
Dir.mktmpdir do |dir|
  here = Socket.sockaddr_un(dir + "/s")
  name = "\0spinel-#{Process.pid}"
  taker = Socket.new(:UNIX, :DGRAM)
  taker.bind(here)
  giver = Socket.new(:UNIX, :DGRAM)
  giver.bind(Socket.sockaddr_un(name))
  giver.send("one", 0, here)
  giver.send("two", 0, here)
  p taker.recvfrom_nonblock(5)[1].unix_path == name
  p taker.recvfrom(5)[1].unix_path == name
end
