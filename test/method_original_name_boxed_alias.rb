# Method#original_name of an alias's Method that is boxed: taken on an
# object made through a class held in a local, or held in a local that
# may be nil. The name the def gives, by the receiver's class.
class C
  def x = 1
  alias z x
end
class D < C
end
module M
  def mx = 2
  alias mz mx
end
class F
  include M
  def z = 3
end
k = C
o = k.new
p o.method(:z).original_name
p o.method(:x).original_name
m = C.new.method(:z)
m = nil if ARGV.size > 99
p m.original_name
p m.name
ms = [C.new.method(:z), D.new.method(:z), F.new.method(:z), F.new.method(:mz), [1].method(:size)]
ms.each { |e| p [e.name, e.original_name] }
begin
  v = [1, :s][ARGV.size + 1]
  v.original_name
rescue NoMethodError => e
  p e.message
end
