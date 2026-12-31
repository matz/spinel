# `X.new` of a constant the program never defines raises NameError when it is
# reached, whatever the slot its value goes into: a variable that later code
# uses as a Hash, an Array or an Integer was assigned the placeholder of an
# unknown value, which did not compile as C.
def try
  yield
rescue NameError => e
  puts "#{e.message} #{e.name.inspect} #{e.receiver}"
end
try { h = Nope.new("x"); h[:a] = 1; p h }
try { h = {}; h = Nope.new; h[:a] = 1; p h }
try { h = Nope.new; h[:a] ||= 1; p h }
try { a = Nope.new; a << 1; p a }
try { a = [1]; a = Nope.new(a); p a }
try { n = 1; n = Nope.new; p n }
try { f = 1.5; f = Nope.new; p f }
try { s = "a"; s = Nope.new if s.size > 0; p s }
class Holder
  def initialize(on) = @h = on ? Nope.new : {}
  def set = @h[:a] = 1
end
try { Holder.new(true).set }
p Holder.new(false).set
def made = Nope.new
try { h = made; h["k"] = 1 }
