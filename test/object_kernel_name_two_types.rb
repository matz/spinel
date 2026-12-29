# A name of a Kernel function that Object defines twice, with answers of two
# types: a bare call in a method that runs under both takes the version that
# is there, and no call is refused as one of the builtin's private method.
class Object; def puts(*a) = nil; end
class Object; def rand(*a) = 1; end
class Object; def sleep(*a) = 1; end

def out(x) = puts(3)
def num(x) = rand(3)
def zzz(x) = sleep(0)

p out(1), num(1), zzz(1)

class Object; def puts(*a) = :n; end
class Object; def rand(*a) = :n; end
class Object; def sleep(*a) = "s"; end
p out(1), num(1), zzz(1)

# a module prepended to Object after the first call answers from there on
class Object; def print(*a) = 1; end
def pr(x) = print("x")
p pr(1)
module Ahead
  def print(*a) = [:ahead, super]
end
class Object; prepend Ahead; end
p pr(1)

# a call that runs before the first def keeps the builtin's method
def fmt(x) = format("%d", 3)
p fmt(1)
class Object; def format(*a) = 1; end
p fmt(1)
class Object; def format(*a) = :n; end
p fmt(1)
