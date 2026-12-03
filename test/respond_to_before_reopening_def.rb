# respond_to?, method_defined? and defined? of a method that a later
# reopening adds answer false before the reopening runs, as a call there
# raises NoMethodError, and true after it.
class H
  def baz = "old"
end
h = H.new
p h.respond_to?(:qux), H.method_defined?(:qux), H.public_method_defined?(:qux)
p defined?(h.qux)
p h.respond_to?(:baz)
def probe(o) = o.respond_to?(:qux)
p probe(h)
class H
  def qux = 1
end
p h.respond_to?(:qux), H.method_defined?(:qux)
p defined?(h.qux)
p probe(h)
p h.qux

class J
  def self.mk = new
end
j = J.mk
p j.respond_to?(:late), J.respond_to?(:cl)
class J
  def late = :l
  def self.cl = :c
end
p j.respond_to?(:late), J.respond_to?(:cl), j.late, J.cl
