# instance_method on a class read out of a mixed Array, which the walk
# bounds to one class, answers the UnboundMethod, with the class
# reopened later or not.
class A
  def m = :a1
end
class B
  def m = :b1
end
class K
end

um = [A, 2.5][0].instance_method(:m)
p um.name
p um.bind_call(A.new)
p um.owner

x = [B, 1][0]
u2 = x.instance_method(:m)
p u2.bind_call(B.new)

begin
  [K, 2.5][0].instance_method(:nope)
rescue NameError => e
  p e.class
  p e.message
end

begin
  [A, "s"][1].instance_method(:m)
rescue NoMethodError => e
  p e.class
end

class A
  def z = 1
end
class K
  def z = 2
end
p A.new.z + K.new.z
