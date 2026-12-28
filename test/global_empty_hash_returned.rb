# A global that only ever holds an empty Hash, and a class body's local that a
# defined method's block reads: what returns it, holds it or calls it sees the
# Hash.
$h = {}
def f = $h
def pass(x) = x
p f, f.size, f.empty?, pass($h), [$h, 1], { k: $h }
x = f
p x, x.equal?($h), x.class

$n = Hash.new
def n = $n
p n, n.keys

$or ||= {}
def orw = $or
p orw

class Box
  h = {}
  a = []
  k = {}.freeze
  define_method(:hash_of) { h }
  define_method(:both) { [h, a] }
  define_method(:frozen) { k }
  define_method(:sizes) { h.size + a.size }
  define_singleton_method(:q) { h }
end
b = Box.new
p b.hash_of, b.both, b.frozen, b.frozen.frozen?, b.sizes, Box.q, b.hash_of.equal?(Box.q)

# a class method's empty keyword rest, which the method it defines reads
class Opt
  def self.opt(n, **rest)
    define_method(n) { rest }
  end
  opt :z
end
p Opt.new.z, Opt.new.z.size

# filled later through what the method answers
$t = {}
def t = $t
p t
t[:a] = 1
t["b"] = [2]
p t, $t.size
