# A send of send runs one name at a time; public_send among them reaches a
# public method alone.
class Box
  def pub = :pub
  def a = send(:public_send, :sec)
  def b = public_send(:send, :sec)
  def c = send(:send, :sec)
  def d = send(:public_send, :pub)
  def e = send(:__send__, "send", :add, 1, 2)
  def f = public_send(:public_send, :sec)
  def g = send(:send, :puts, "x")
  def h = __send__(:send, :val=, 4)
  attr_accessor :val
  private
  def sec = :sec
  def add(a, b) = a + b
end
x = Box.new
%i[a b c d e f g h].each do |m|
  p [m, x.send(m)]
rescue NoMethodError => e
  puts "#{m}: #{e.message}"
end
p x.val
# (a send of the class's own takes the names as they are written)
class Own
  def send(*a) = [:own, a]
  def a = send(:send, :x)
  def b = __send__(:send, :x)
end
p Own.new.a, Own.new.b
