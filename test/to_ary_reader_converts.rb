# An attr_reader named to_ary converts as a def does: its own class's, inherited, or a module's.
class R
  attr_reader :to_ary, :other
  def initialize(v) = (@to_ary = v; @other = 9)
end
class Sub < R
  def to_ary = super + [3]
end
module M
  attr_reader :to_ary
end
class Q
  include M
  def initialize = @to_ary = %w[a b]
end
class W
  private attr_reader :to_ary
  def initialize = @to_ary = [5, 6]
  def mine = to_ary
end
class A
  attr_reader :list
  alias to_ary list
  def initialize = @list = [7, 8]
end
class Sg
  class << self
    attr_accessor :to_ary
  end
  self.to_ary = [1, 2]
end
class Un
  attr_reader :to_ary
end
r = R.new([1, 2])
a, b = r
p a, b, r.to_ary, r.other
a, b, c = Sub.new([1, 2])
p a, b, c
a, *b = Q.new
p a, b
a, b = W.new
p a, b, W.new.mine
begin
  W.new.to_ary
rescue NoMethodError => e
  puts e.message[/private method 'to_ary'/]
end
a, b = A.new
p a, b
p Sg.to_ary
a, b = Un.new
p a.class, b
[[r, 3], [Q.new, 4]].each { |(x, y), z| p x, y, z }
p [[1, 2], r].to_h { |k, v| [k, v] }
p [3].concat(r), [1, 9] & r, [9] | r, [1, 2, 9] - r, [0].zip(r), [[0, 0], r].transpose
puts r
puts [r]
p R.instance_methods(false).sort, R.instance_method(:to_ary).arity, r.respond_to?(:to_ary), R.method_defined?(:to_ary)
p r.method(:to_ary).call, R.instance_method(:to_ary).owner, r.public_send(:to_ary)
p r.instance_variables

class Base
  attr_reader :to_ary
  def initialize(v) = @to_ary = v
end
class Child < Base
end
class Grandchild < Child
end
k, l = Child.new([5, 6])
p k, l
k, l = Grandchild.new([5, 6])
p k, l

module Acc
  attr_accessor :to_ary
end
class Inc
  include Acc
end
class Inc2 < Inc
end
class Inc3 < Inc2
  protected :to_ary
end
class Inc4 < Inc
  attr_reader :to_ary
end
class Inc5 < Inc
  undef_method :to_ary
end
[Inc, Inc2, Inc3, Inc4, Inc5].each do |k|
  o = k.new
  o.to_ary = [1, 2]
  a, b = o
  p a.class, b, Array(o).size
end
q = Inc2.new
q.to_ary = [3, 4]
a, b = q
p a, b, [0] + q, q.to_ary
q = Inc4.new
q.to_ary = %w[x y]
a, b = q
p a, b
class Any
  attr_accessor :to_ary
end
o = Any.new
o.to_ary = nil
a, b = o
p a.class, b
o.to_ary = 5
begin
  a, b = o
rescue TypeError => e
  puts e.message
end
