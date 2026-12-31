# A key or value of another kind stored into what a method answers, where the
# answer is one of several Hashes of different kinds: the Hash that cannot hold
# it becomes the general one.
class A; CACHE = {}; end
class B; CACHE = { z: 0 }; end
def cache(k) = k::CACHE
cache(A)[:a] = 1
cache(B)["b"] = [2]
p A::CACHE, B::CACHE

# through a class method's local
class Base
  def self.table
    k = self
    k::TABLE
  end
  def self.add(k, v) = table[k] = v
end
class C < Base; TABLE = {}; end
class D < Base; TABLE = { z: 0 }; end
C.add(:a, 1)
D.add("b", [2])
p C.table, D.table

# ||= and store
class E; MEMO = {}; end
class F; MEMO = { z: 0 }; end
def memo(k) = k::MEMO
memo(E)[:a] = 1
memo(F)["b"] ||= [2]
memo(F).store(3, 4)
p E::MEMO, F::MEMO

# no argument
class G; LAST = {}; end
class H; LAST = { z: 0 }; end
def recent = [G, H].last::LAST
recent["b"] = [2]
p G::LAST, H::LAST

# a Hash or an Array
I = { a: 1 }
J = [1, 2]
def pick(f) = f ? I : J
pick(true)["b"] = 2
pick(false)[1] = "s"
p I, J
