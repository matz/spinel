# A lambda literal passed with `&` stays a lambda: its arity is checked and
# its `return` leaves the lambda, not the method. A Symbol's block made a
# Proc is the Symbol's lambda.
def block_get(&block) = block
l = block_get(&lambda { |a| a })
p l.lambda?
p((l.call(1, 2) rescue $!.class))
p((l.call rescue $!.class))

def ret_test
  l = block_get(&lambda { return 1 })
  l.call
  :after
end
p ret_test

def each_ret
  [1, 2].each(&lambda { |a| return a * 10 })
  :after
end
p each_ret

def yield_two = yield(1, 2)
p yield_two(&lambda { |a, b| a + b })
p((yield_two(&lambda { |a| a }) rescue $!.class))
p(([[1, 2]].each(&lambda { |a, b| }) rescue $!.class))
p [1, 2].map(&lambda { |x| x * 2 })
p yield_two(&lambda { |a, b| next a - b })

p proc(&lambda { 1 }).lambda?
p Proc.new(&lambda { 1 }).lambda?
p block_get(&proc { |a, b| [a, b] }).lambda?

s = block_get(&:upcase)
p s.lambda?
p s.arity
p s.parameters
p s.call("a")
p((s.call rescue $!.message))
