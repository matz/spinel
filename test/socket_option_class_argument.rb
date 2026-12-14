require "socket"
a, b = UNIXSocket.pair
begin
  a.shutdown(String)
rescue TypeError => e
  puts e.message
end
module SocketArgument; end
begin
  a.getsockopt(SocketArgument, :TYPE)
rescue TypeError => e
  puts e.message
end
begin
  a.setsockopt(:SOCKET, Array, 1)
rescue TypeError => e
  puts e.message
end
