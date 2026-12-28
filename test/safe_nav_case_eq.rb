# `x&.===(y)` on a nil receiver answers nil and leaves y unevaluated, for every
# kind of receiver whose `===` is dispatched on a boxed or a Proc value. It ran
# the argument and answered false.
def say(v) = (puts "arg"; v)

def range(f) = f ? (1..3) : nil
def regex(f) = f ? /a/ : nil
def klass(f) = f ? Integer : nil
def sym(f) = f ? :s : nil
def list(f) = f ? [1] : nil
def str(f) = f ? "s" : nil
def num(f) = f ? 1 : nil
def pr(f) = f ? proc { |v| v } : nil
def lam(f) = f ? ->(v) { v } : nil
def cur(f) = f ? proc { |a, b| a }.curry : nil
def meth(f) = f ? 1.method(:+) : nil

[true, false].each do |f|
  p range(f)&.===(say(2))
  p regex(f)&.===(say("a"))
  p klass(f)&.===(say(1))
  p sym(f)&.===(say(:s))
  p list(f)&.===(say([1]))
  p str(f)&.===(say("s"))
  p num(f)&.===(say(1))
  p pr(f)&.===(say(4))
  p lam(f)&.===(say(5))
  p cur(f)&.===(say(6)).class
  p meth(f)&.===(say(2))
end

# the typed receivers, not out of a method
f = proc { |v| v + 1 }
p f&.===(say(1))
g = nil
g = proc { |v| v } if ARGV.size > 0
p g&.===(say(1))

# without `&.`, unchanged
p range(true) === 2
p regex(true) === "cat"
p pr(true) === 7
