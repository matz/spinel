# super_method of a Method by a name the run gives, of a method a
# conditional prepend may put a module copy in front of, and of an
# alias of a method with a builtin one behind it.
module M
  def greet(x) = "M#{x}"
end
class K
  def only_k = :k
end
class L < K
  def hi = 2
  def greet(x) = "L#{x}"
  prepend M if ARGV.size == 1
end
o = L.new
[:hi, :greet, :only_k].each do |s|
  m = o.method(s)
  sm = m.super_method
  p [s, m.owner, sm&.owner]
  p sm.call(1) if sm
end
class C
  def to_s = "c"
  alias fresh to_s
  def a = 1
end
p C.new.method({ k: :fresh, j: nil }[:k]).super_method.name
[:fresh, :to_s, :a].each { |s| p [s, C.new.method(s).super_method&.owner] }
