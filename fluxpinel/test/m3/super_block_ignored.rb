# a bare super hands on the block of its method to a builtin that takes none
class A
  attr_accessor :v
  def initialize; @v = [1]; end
  def dup; d = super; yield d if block_given?; d; end
  def clone(freeze: nil); d = super; yield d if block_given?; d; end
  def freeze(&b); super(&b); end
  def to_s; super; end
  def inspect(&b); super(&b).class; end
  def hash(&b); super(&b).class; end
end
a = A.new
p a.dup { |d| d.v = 5 }.v, a.v
p a.clone { |d| d.v = 6 }.v
p a.to_s { 1 }.class, a.inspect { 1 }, a.hash { 1 }
p a.freeze { 1 }.frozen?, a.dup { |d| d.v = 7 }.frozen?, a.clone.frozen?
class A
  def tap = super
  def itself = super
end
p a.tap { |v| p v.equal?(a) }.equal?(a)
p a.itself { raise "unexpected yield" }.equal?(a)
