# public_send(:send, ...) does not reach a private send of the class's own.
class C
  def go = public_send(:send, :x)
  private def send(*a) = [:own, a]
  def x = 1
end
begin
  p C.new.go
rescue NoMethodError => e
  puts e.message.sub(/0x\h+/, "")
end

class Open
  def go = public_send(:send, :x)
  def deep = send(:public_send, :x)
  def send(*a) = [:own, a]
  def x = 1
end
p Open.new.go, Open.new.deep
