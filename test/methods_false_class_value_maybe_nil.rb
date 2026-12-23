# methods(false) is the receiver's singleton list, as singleton_methods(false)
# is, on a value the run gives: a class held in a local that may be nil, a
# class or an object read out of an Array, and nil itself (whose list is
# empty).
class Twice
  def self.k = 1
  def x = 2
end
class Sub < Twice
  def self.s = 3
end

k = Twice
k = nil if ARGV.size > 99
p k.methods(false)
p k.methods(nil)
p k.singleton_methods(false)

j = Twice
j = nil if ARGV.size < 99
p j.methods(false)
p j.singleton_methods(false)
p j.singleton_methods

v = [Sub, Twice, nil][ARGV.size]
p v.methods(false).sort
p v.singleton_methods.sort
w = [nil, Sub][ARGV.size]
p w.methods(false)

o = Object.new
def o.q = 1
p [o, 1][ARGV.size].methods(false)
p Twice.methods(false)
p Sub.methods(false)
