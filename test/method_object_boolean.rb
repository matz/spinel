# method(:m) on true and false, for a method the program defines
class TrueClass; def nm = [self]; def two(a) = [self, a]; end
class FalseClass; def fm = [self]; end
class Object; def om = [:om, self]; end
def t
  p yield
rescue NameError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
x = true
t { true.method(:nm).call }
t { x.method(:nm).call }
t { true.method(:two).call(1) }
t { true.method(:two).call }
t { true.method(:nm).owner }
t { true.method(:nm).arity }
t { true.method(:nm).name }
t { true.method(:nm).unbind.bind_call(true) }
t { false.method(:fm).call }
t { false.method(:fm).owner }
t { true.method(:om).call }
t { false.method(:om).call }
t { false.method(:nm) }
t { true.method(:zzz) }
t { [1].map { true.method(:nm) }.map(&:call) }
t { [true, false].map { |v| v.method(:om).call } }
def q(b) = b.method(:om).call
t { [q(true), q(false)] }
# a parameter's own count, a local a block argument also captures from, and a def of the name in Object too
class TrueClass; def opt(a = 1) = [a]; def one = :one; def inspect_me = "me"; end
class FalseClass; def al = :al; end
y = true
t { y.method(:opt).call }
t { [1].map(&y.method(:opt)) }
z = true && false
t { z.method(:al).call }
