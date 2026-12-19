# A Method's receiver through super_method, a local the loop rebinds to each
# parent in turn, and one that may be nil.
class A
  def f = 1
end
class B < A
  def f = 2
end
class C < B
  def f = 3
end
m = C.new.method(:f)
chain = []
sm = m
while sm
  chain << [sm.owner, sm.call, sm.receiver.class]
  sm = sm.super_method
end
p chain
x = B.new.method(:f).super_method
y = x.super_method
p [x.owner, y]
p(y && y.receiver)
p(x && x.receiver.class)
z = ARGV.empty? ? x : nil
p z&.super_method
p(z && z.super_method)
w = ARGV.empty? ? B.new.method(:f) : nil
p w.super_method.owner
p w.super_method.super_method
