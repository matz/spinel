# A Symbol, a Hash, a Method or a curried lambda given as a block argument is
# a lambda once a method holds it, also where only the run time knows its
# kind; `lambda(&x)` takes it.
def held(&b) = b
def through(&b) = lambda(&b)

sym = [:to_s, 1][0]
hash = [{ a: 1 }, 1][0]
meth = [3.method(:+), 1][0]
lam = [-> { 5 }, 1][0]
blk = [proc { 6 }, 1][0]

p held(&sym).lambda?, held(&hash).lambda?, held(&meth).lambda?, held(&lam).lambda?, held(&blk).lambda?
p held(&:to_s).lambda?, held(&{ a: 2 }).lambda?
p held(&sym).arity, held(&sym).parameters, held(&sym).call(5)
p proc(&sym).lambda?, proc(&sym).call(8)

p lambda(&sym).call(3), lambda(&hash).call(:a), lambda(&meth).call(4), lambda(&lam).call
p through(&sym).call(3), through(&hash).call(:a), through(&meth).call(4), through(&lam).call
p through(&{ a: 2 }).call(:a), through(&:to_s).call(9)

def refused
  yield
rescue ArgumentError => e
  puts e.message
end
refused { lambda(&blk) }
refused { through(&blk) }
refused { through { 1 } }

def one = yield([7, 8])
first = [:first, 1][0]
p one(&first), [[1, 2], [3, 4]].map(&first)
