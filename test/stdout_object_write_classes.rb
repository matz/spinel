# puts calls the write of an object that stands in for $stdout, which no other
# builtin sees: the runtime may call its other methods too, as the Method of its
# own call does here, with what the program hands them.
class A
  def tagged = "a"
  def only_a = 1
end

class B
  def tagged = "b"
  def only_b = [:b]
end

class C
  def tagged = 3
end

class Sink
  def initialize = @got = []
  def write(*parts) = (@got.concat(parts); 1)
  def got = @got.size
  def call(x) = x.tagged
end

s = Sink.new
$stdout = s
puts "hi"
$stdout = STDOUT
p s.got > 0
c = s.method(:call)
p c.call(B.new), c.call(A.new)
p s.call(C.new)
