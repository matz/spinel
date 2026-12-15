# spinel: int64
require "socket"
a, b = UNIXSocket.pair
[-1, 3, 4294967296, -4294967296].each do |how|
  begin
    a.shutdown(how)
  rescue => e
    puts e.class
    puts e.message
  end
end
p a.shutdown(Socket::SHUT_WR)
p b.read
a.close
begin
  a.shutdown(3)
rescue => e
  puts e.class
end
