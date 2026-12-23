# A splat into a builtin on a boxed receiver, beside a user method of the
# name, in a program that gives a builtin class a method the builtin never
# calls (as json's to_json is): the builtin still answers
class Integer
  def zork = 1
end
class Own
  def union(*a) = [:own, a]
  def difference(*a) = [:own, a]
  def intersection(*a) = [:own, a]
  def merge!(*a) = [:own, a]
  def squeeze(*a) = [:own, a]
  def center(*a) = [:own, a]
  def take(*a) = [:own, a]
end

def un(o, *a) = o.union(*a)
def di(o, *a) = o.difference(*a)
def is(o, *a) = o.intersection(*a)
def mb(o, *a) = o.merge!(*a)
def sq(o, *a) = o.squeeze(*a)

own = Own.new
p un([[1], own][0], [2], [3]), un([[1], own][1], 2)
p di([[1, 2, 3], own][0], [2], [3]), di([[1], own][1], 2)
p is([[1, 2], own][0], [2, 3]), is([[1], own][1], 2)
h = { a: 1 }
p mb([h, own][0], { b: 2 }, { c: 3 }), mb([h, own][1], 2)
p h
p sq(["aabb", own][0], "a"), sq(["aabb", own][1], 2)
p 5.zork

# a name of at most two arguments still converts an object of the program's
# and takes a subclass instance
class Six
  def to_int = 6
end
class Sub < Array
end
def ce(o, *a) = o.center(*a)
def ta(o, *a) = o.take(*a)
sub = Sub.new
sub << 1 << 2
p ce(["ab", own][0], Six.new), ce([own, "ab"][0], 1)
p ta([sub, own][0], 1), ta([own, sub][0], 1)
