# super_method of an inherited class method's Method held in a local the
# program writes again runs the parent's method on the class the Method
# was looked up on.
class P
  def self.tag = self
end
class C < P
  def self.tag = super
end
class D < C; end
class E < C; end

m = D.method(:tag)
p m.super_method.to_proc.call
m = (m.is_a?(String) ? m.itself : m); p m.super_method.super_method

n = D.method(:tag)
p n.super_method.call
n = E.method(:tag) if ARGV.empty?
p n.super_method.call, n.call, n.super_method.owner

k = D.method(:tag)
k = k.itself
p k.super_method.call, k == D.method(:tag), k == E.method(:tag)
