# spinel: int64 -- the receivers below pass 2^31 (a Bignum)
# Integer.instance_method(:sym) captured unbound: the wrapper's receiver may
# be a fixnum or a boxed Bignum, so bind and bind_call take either.
big = 10**30

p Integer.instance_method(:to_s).bind(big).call
p Integer.instance_method(:to_s).bind_call(big)
p Integer.instance_method(:to_s).bind(5).call
p Integer.instance_method(:to_s).bind_call(5)
p Integer.instance_method(:to_s).bind(255).call(16)
p Integer.instance_method(:to_s).bind_call(big, 16)

p Integer.instance_method(:==).bind(big).call(big)
p Integer.instance_method(:==).bind(big).call(5)
p Integer.instance_method(:==).bind_call(5, big)
p Integer.instance_method(:==).bind_call(big, big)
p Integer.instance_method(:==).bind_call("x", 5) rescue puts "TypeError-mismatch"

p Integer.instance_method(:+).bind(big).call(1)
p Integer.instance_method(:+).bind_call(big, 1)
p Integer.instance_method(:+).bind_call(1, big)
p Integer.instance_method(:-).bind(big).call(1)

begin
  Integer.instance_method(:to_s).bind("x")
rescue TypeError => e
  puts e.message
end
begin
  Integer.instance_method(:to_s).bind_call("x")
rescue TypeError => e
  puts e.message
end

class Integer
  def double = self * 2
  def plus(x) = self + x
  def twice = yield(self)
end
m = Integer.instance_method(:double)
p m == Integer.instance_method(:double)
p m.owner, m.arity, m.parameters
p m.bind(big).call
p m.bind_call(big)
p m.bind(21).call
p big.double
p Integer.instance_method(:plus).bind(big).call(2)
p Integer.instance_method(:plus).bind_call(5, 2)
p Integer.instance_method(:twice).bind(big).call { |v| v + 1 }
p Integer.instance_method(:twice).bind_call(5) { |v| v * 3 }
