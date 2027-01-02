# A def at the top level comes before the method of Kernel in a send.
class Early; end
p 5.send(:proc) { 1 }.call, 5.send(:catch) { 2 }

def proc(&b) = [:top_proc, self.class, b.call]
def lambda(*a, &b) = [:top_lambda, a, b&.call]
def catch(tag = nil) = [:top_catch, tag, yield]
def at_exit = [:top_at_exit, yield]
def loop = [:top_loop, yield]

[5, 1.5, "s", :s, nil, true, [1], { a: 1 }, 1..2, String, Early, Comparable, Early.new, self].each do |o|
  p o.send(:proc) { 1 }, o.__send__(:lambda, 7) { 2 }, o.send(:catch, :t) { 3 }, o.send(:at_exit) { 4 }
  p o.send(:loop) { 5 }
end
p Struct.new(:a).new(1).send(:proc) { 6 }[2]
p 5.send(:lambda)
begin
  5.public_send(:catch) { }
rescue NoMethodError => e
  p e.message
end

# a def in the class of the receiver comes before the one of Object
class Integer
  def proc = [:integer, yield]
end
p 5.send(:proc) { 8 }, "s".send(:proc) { 9 }
