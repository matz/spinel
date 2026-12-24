# An Enumerable method on a boxed receiver runs Enumerable's where a module Object includes has a method of the
# program's by the name, at any depth
module Mx; def flat_map(&b) = :deep; end
module Mz; include Mx; def group_by(&b) = :own; def one?(&b) = :own; end
class Object; include Mz; end
class Inc
  include Enumerable
  def each = (yield 3; yield 1)
end
class Foo; include Mz; end
class Bar
  include Enumerable
  include Mz
  def each = yield(9)
end
class Plain; end
def v(x) = x
v("s")
[[3, 1], {a: 1}, (1..2), Inc.new, Foo.new, Bar.new, Plain.new].each do |x|
  p x.flat_map { [1] }, x.group_by { 1 }, x.one? { true }
end
