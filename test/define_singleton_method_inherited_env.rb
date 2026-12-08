# A define_singleton_method block in a class method that closes over the
# method's locals, where a subclass may run the method: each run defines the
# method on the class it runs on, with the environment of that run, and a
# subclass that has not run it yet inherits the nearest superclass's method
# and environment. An unrelated class's method of the same name, which the
# record cannot tell from this one, does not change that.
class Single
  def self.mk(n)
    define_singleton_method(:g) { n }
    :ok
  end
end
class SubSingle < Single; end
class Other
  def self.mk(n) = n
end
Single.mk(1)
Other.mk(5)
p Single.g
p SubSingle.g
SubSingle.mk(2)
p SubSingle.g, Single.g

# A counter per class, kept across calls and a GC
class Base
  def self.counter(start = 0)
    n = start
    define_singleton_method(:counter) { n += 1 }
    n
  end
end
class A < Base; end
class AA < A; end
class B < Base; end
class C < Base; end
p B.counter(5), B.counter, B.counter
p A.counter, A.counter, A.counter
p AA.counter, AA.counter, A.counter
p Base.counter, Base.counter, B.counter
GC.start
p A.counter, AA.counter, B.counter, Base.counter, C.counter

# A memoized Hash per class: a store through the answer reaches the class's own
class Registry
  def self.table
    map = {}
    define_singleton_method(:table) { map }
    map[:owner] = name
    map
  end
end
class R1 < Registry; end
class R2 < R1; end
k = [R1, R2, Registry][ARGV.size]
k.table[:x] = 1
R2.table[:y] = 2
p R1.table, R2.table, Registry.table
