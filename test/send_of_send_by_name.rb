# A name given to a send that is send, __send__ or public_send itself: the next
# argument is the name of the method.
class Real
  def greet(a = 1, k: 0) = [:hi, a, k]
  def other = :o
  def twice = yield(yield(3))
  private def hidden = :h
end
class Forward < BasicObject
  def initialize(to) = @to = to
  def method_missing(name, *args, &blk) = @to.__send__(name, *args, &blk)
end

d = Forward.new(Real.new)
w = %w[greet other].last
p d.send(w), d.public_send(w), d.send(:greet, 5)
p d.send(:twice) { |x| x * x }, d.send(:hidden)
begin
  d.public_send(:hidden)
rescue NoMethodError => e
  puts e.message
end

r = Real.new
[:send, :__send__, :public_send].each { |n| p r.send(n, :greet, 7, k: 2) }
n = [:send, :other].first
p r.public_send(n, :hidden), [4, 5].send(n, :last)
begin
  r.send(n, 5)
rescue TypeError => e
  puts e.message
end
