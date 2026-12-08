# A singleton method of the receiver answers a call in a method body ahead
# of the class's undef, as CRuby: the undef in force at the body's def does
# not send the call to method_missing for an object with its own method.
class Solo
  def hi = 1
  undef hi
  def method_missing(n, *) = [:solo, n]
  def go = hi
end
s1 = Solo.new
def s1.hi = 5
p s1.go
module Sext
  def hi = 6
end
s2 = Solo.new
s2.extend(Sext)
p s2.go
s3 = Solo.new
class << s3
  def hi = 7
end
p s3.go
s4 = Solo.new
s4.define_singleton_method(:hi) { 8 }
p s4.go
