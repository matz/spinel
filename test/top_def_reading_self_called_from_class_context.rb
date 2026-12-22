# A top-level def that reads self, called from a class body, a method of
# a class, a Class.new or Module.new block, or a Struct.new block's method,
# directly or through another top-level def: self is the caller's
def who = self
def tag = self.class
def outer = who
def plain(x) = x * 2
class K
  p who, tag
  def m = [who, tag, outer]
  def self.c = [who, tag]
  def n = plain(3)
  def inspect = "#<K>"
end
p K.new.m, K.c, K.new.n, who, tag, outer
C = Class.new { p tag; p who.class }
M = Module.new { p who.class }
S2 = Struct.new(:a) { def w = who }
p S2.new(1).w
class Object; def via_obj = outer; end
p 5.via_obj
o = Object.new
def o.inspect = "#<o>"
p o.instance_eval { who }
