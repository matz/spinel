require "socket"
class Name
  def initialize(text)
    @text = text
  end
  private
  def to_str
    puts @text
    @text
  end
end
class BadName
  def to_str = 7
end
def argument(text)
  puts "arg #{text}"
  Name.new(text)
end
a, b = UNIXSocket.pair
p(a.getsockopt(argument("SOCKET"), argument("TYPE")).int == Socket::SOCK_STREAM)
p a.setsockopt(argument("SOCKET"), argument("KEEPALIVE"), true)
begin
  a.shutdown(BadName.new)
rescue TypeError => e
  puts e.message
end
p a.shutdown(argument("WR"))
p b.read
class NilName
  private
  def to_str
    puts "nil to_str"
    nil
  end
  def to_int
    puts "to_int"
    1
  end
end
class Boom
  def to_str
    puts "boom to_str"
    raise "boom"
  end
end
class BoomStrGoodInt
  private
  def to_str
    puts "boom_str_good_int to_str"
    raise "boom_str"
  end
  def to_int
    puts "boom_str_good_int to_int"
    1
  end
end
a, b = UNIXSocket.pair
begin
  p a.shutdown(NilName.new)
rescue => e
  puts e.message
end
begin
  a.getsockopt(999999, Name.new("TYPE"))
rescue TypeError => e
  puts e.message
end
begin
  a.setsockopt(999999, Name.new("KEEPALIVE"), 1)
rescue TypeError => e
  puts e.message
end
begin
  a.getsockopt(999999, BoomStrGoodInt.new)
rescue SystemCallError
end
begin
  a.setsockopt(999999, BoomStrGoodInt.new, 1)
rescue SystemCallError
end
a.close
begin
  a.getsockopt(Boom.new, :TYPE)
rescue => e
  puts e.message
end
begin
  a.shutdown(Boom.new)
rescue => e
  puts e.message
end
