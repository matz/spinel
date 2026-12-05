# entries with a forwarded &b on a receiver that may be an Array or an
# object whose class has method_missing: the Array answers its elements,
# and the object's method_missing takes the call
class Hook
  def method_missing(n, *a, &b) = [:mm, n, a]
  def respond_to_missing?(*) = true
end

def ent(o, &b) = o.entries(&b)

p ent([3, 1, 2]), ent(Hook.new), ent({a: 1})
