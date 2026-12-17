# In a class with a method_missing, a bare call in an instance method reaches the receiver's own singleton method
# of the name (`def s1.hi`, `extend`, `class << s`): only an object whose singleton class lacks it takes the hook.
class Solo
  def method_missing(n, *) = [:mm, n]
  def go = hi
end
s1 = Solo.new
def s1.hi = 5
p s1.go
s2 = Solo.new
def s2.other = 0
p s2.go
module Hi; def hi = 7; end
s3 = Solo.new
s3.extend(Hi)
p s3.go
s4 = Solo.new
class << s4
  private def hi = 8
end
p s4.go
p Solo.new.go

class Pair
  def method_missing(n, *) = [:pmm, n]
  def go = hi
end
class SubPair < Pair; end
q1 = SubPair.new
def q1.hi = 9
p q1.go, SubPair.new.go, Pair.new.go

class Gone
  def hi = 1
  undef hi
  def method_missing(n, *) = [:gmm, n]
  def go = hi
end
p Gone.new.go
g1 = Gone.new
def g1.hi = 5
p g1.go
