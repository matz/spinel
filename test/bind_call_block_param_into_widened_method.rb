def show(v) = v
show("s") if ARGV.size > 99

out = []
Array.instance_method(:each).bind_call([1, 2]) { |x| out << show(x) }
p out
p Array.instance_method(:map).bind_call([1, 2]) { |x| show(x) }
out2 = []
Hash.instance_method(:each).bind_call({a: 1}) { |k, v| out2 << show(v) }
p out2
out3 = []
Integer.instance_method(:times).bind_call(2) { |i| out3 << show(i) }
p out3

# a method of the program: its &block, and its yield
class K
  def initialize(n) = @n = n
  def each_twice(&b)
    b.call(@n)
    b.call(@n + 1)
  end
  def give(a) = yield(a, @n)
end
out4 = []
K.instance_method(:each_twice).bind_call(K.new(5)) { |x| out4 << show(x) }
p out4
p K.instance_method(:give).bind_call(K.new(7), 3) { |a, n| show(a + n) }
