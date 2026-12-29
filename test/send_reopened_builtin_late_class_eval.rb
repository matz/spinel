# `x.send(:m)` in a block, where a `class_eval` later in the same block
# defines m in the receiver's class: the first send runs before that def,
# so it gets the top-level def.
def foo = :top
[1].each do |i|
  p i.send(:foo)
  Numeric.class_eval { def foo = :num }
end
1.times do
  p nil.send(:foo)
  NilClass.class_eval { def foo = :nil }
end
1.times do
  p true.send(:foo)
  TrueClass.class_eval { def foo = :t }
end

def bar = :top
p nil.send(:bar)
class NilClass
  def bar = :nilbar if false
end
p nil.send(:bar)
