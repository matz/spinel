# A call a word over an inherited method guards evaluates its operands as
# CRuby does: all of them, in order, before the method is looked up.
class SplatBase
  private
  def all(*a) = a
end
class SplatInts < SplatBase
  def self.open! = public(:all)
end
class SplatStrs < SplatBase
  def self.open! = public(:all)
end
class SplatMixed < SplatBase
  def self.open! = public(:all)
end
class SplatShrunk < SplatBase
  def self.open! = public(:all)
end

# the operand after the splat runs the word, and the call sees it
ints = [1, 2]
p SplatInts.new.all(*ints, (SplatInts.open!; 3))
strs = ["a", "b"]
p SplatStrs.new.all(*strs, (SplatStrs.open!; "c"))
mixed = [1, "b"]
p SplatMixed.new.all(*mixed, (SplatMixed.open!; :c))
# and the splat keeps the elements it had when it was read
list = [1, 2]
p SplatShrunk.new.all(*list, (SplatShrunk.open!; list.pop))
p list

# a key read from a variable is read before its value runs
class KeyBase
  private
  def kw(h = {}) = h
end
class KeyUnder < KeyBase
  def self.open! = public(:kw)
end
o = KeyUnder.new
k = :x
p o.kw(k => (k = :y; KeyUnder.open!; 1))
p k

# a `send` a later def of the class answers runs no word
class SendBase
  private
  def a = 7
end
class SendUnder < SendBase
  def self.open! = send(:public, :a)
  def self.send(*) = nil
end
SendUnder.open!
begin
  p SendUnder.new.a
rescue NoMethodError => e
  puts e.message
end
