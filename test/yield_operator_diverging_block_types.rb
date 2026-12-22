# A builtin arithmetic operator on a yield, from a method whose blocks answer
# different types at different call sites. The operator was typed from the
# first site's block, so `yield + yield` with a String block and then a Float
# one put the Float into a `const char *` and the C did not compile. Codegen
# already lowers the operator per site; its result is now boxed into the
# method's value.

def twice = yield + yield
p twice { "a" }
p twice { 1.5 }
p twice { 7 }

def doubled = yield * 2
p doubled { "ab" }
p doubled { 2.5 }
p doubled { 4 }

def diff = yield - yield
p diff { 5 }
p diff { 1.5 }

def halves = yield / 2
p halves { 7 }
p halves { 7.0 }

def rem = yield % 3
p rem { 7 }
p rem { 7.5 }
p rem { "value=%d" }

def plus_one = yield + 1
p plus_one { 7 }
p plus_one { 1.5 }

def product = yield(2) * yield(3)
p product { |x| x }
p product { |x| x.to_f }

# a String receiver converts or refuses the argument, and still answers a
# String (or raises TypeError), whatever the argument's type
def repeat = yield * 2.0
p repeat { "ab" }
p repeat { 1.5 }

def bumped = yield + 1
p bumped { 1.5 }
begin
  p bumped { "a" }
rescue TypeError => e
  puts "TypeError: #{e.message}"
end

def squared = yield * yield
p squared { 3 }
p squared { 1.5 }

# inside another block, and beside a plain yield in an array
def mapped = [1].map { yield + yield }.first
p mapped { "c" }
p mapped { 0.5 }

def pair = [yield + yield, yield]
p pair { "a" }
p pair { 2 }

# the yield as the right operand
def quotient(x) = 12 / yield(x)
p quotient(1) { 5 }
p quotient(1) { 5.0 }
p quotient(1) { 5r }
p quotient(1) { |x| next 5 if x == 1; 5.0 }

def chained(x) = 1 + (20 - yield(x)) * 2
p chained(3) { |x| x }
p chained(3) { |x| x + 0.5 }

def kept(x)
  r = 10 * (yield(x))
  r
end
p kept(3) { |x| x + 0.25 }
p kept(3) { |x| x }

# a block's value the caller holds boxed, beside an Integer block
def run(f) = f.call(5)
puts quotient(3) { |y| y - 1 }
puts run(proc { |y| quotient(y) { |z| 1 } })

# the block's value an operand of its own next call
def nested(x, &b) = b.call(x / b.call(x))
puts nested(5) { |y| y + 1 }
puts nested(6) { |y| 7 }

# a method called on such an operator
def settled(x) = [(10 - yield(x)).floor, (yield(x) + 1 - yield(x)).round, (10 - yield(x)) ** 2 > 60]
p settled(1) { |x| x + 0.25 }
p settled(2) { |x| x }

# an Array on the left keeps the call's own rules
def joined(x) = [1] + yield(x)
p joined(2) { |x| [x] }
begin
  p joined(2) { |x| x }
rescue TypeError => e
  puts "TypeError: #{e.message}"
end

# a Bignum block beside an Integer one
def scaled(x) = yield(x) + 2 * yield(x)
p scaled(1) { |x| 2**65 + x }
p scaled(3) { |x| x * 2 }
