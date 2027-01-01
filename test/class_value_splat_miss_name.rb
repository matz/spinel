# The miss of a call with a splat on a class with no method_missing names the call
# as written, where the program's other classes have one.
class Hook
  def self.method_missing(n, *a, &b) = [:mm, n, a]
end
class Obj
  def method_missing(n, *a, &b) = [:mm, n, a]
end
class Plain
end
def each_one(v, *a)
  p v.map(*a) { |x| x }
rescue NoMethodError => e
  puts e.message
end
each_one([1, 2])
each_one(Obj.new, 3)
each_one(Hook, 3)
each_one(Plain, 3)
