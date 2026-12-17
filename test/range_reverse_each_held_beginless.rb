# reverse_each with a block on a beginless Integer Range held in a local,
# a parameter, a nilable local or an Array element counts down from its
# end until the block breaks; held bounded and Float-ended ones as CRuby.
g = (..5)
p g.reverse_each { |x| break x if x < 3 }
def f(g) = g.reverse_each { |x| break x if x < 2 }
p f(..5)
p f(...4)
h = (..5)
h = nil if ARGV.size > 99
p h.reverse_each { |x| break x if x < 4 }
k = [(..5), 1].first
p k.reverse_each { |x| break x * 10 if x < 1 }
r = (1..4)
out = []
p r.reverse_each { |x| out << x }
p out
r2 = (2...5)
r2.reverse_each { |x| out << x }
p out
p (..3).reverse_each { |x| break x }
def e(g)
  g.reverse_each { |x| p x }
rescue TypeError => ex
  p ex.message
end
e(1..)
def t(g)
  r = g.reverse_each { |x| break x if x < 2 }
  p r
rescue TypeError => e
  p e.message
end
t(..5.0)
t(1..3.5)
t(..3.5)
h = (..2.5)
h = nil if ARGV.size > 9
begin; h.reverse_each { |x| p x; break }; rescue TypeError => e; p e.message; end
h = (1.0..3)
begin; h.reverse_each { |x| p x; break }; rescue TypeError => e; p e.message; end
