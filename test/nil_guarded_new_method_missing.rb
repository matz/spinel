# A call on the object a local that may also be nil makes (`k.new.foo`,
# k a class or nil) reaches the class's method_missing, as it does when
# the object is held in a local first.
class B
  def method_missing(n, *a) = [:mm, n, a]
end

k = B
k = nil if ARGV.size > 99
p((k.new.foo rescue :nme))
p k.new.bar(1, 2)
j = k.new
p j.baz

k = nil if ARGV.size < 99
p((k.new.foo rescue :nme))
