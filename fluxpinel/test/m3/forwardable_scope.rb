# The accessor of a declaration sees no local variable of Forwardable, and a class can have an instance_exec
require "forwardable"
%i[name mod accessor known owner method2 ali target args kw blk source obj].each do |n|
  a = Class.new { extend Forwardable; def_delegators n, :size, :upcase; attr_reader n; define_method(:initialize) { |x| instance_variable_set("@#{n}", x) } }.new("al")
  b = Struct.new(n) { extend Forwardable; def_delegators n, :size, :upcase }.new("bo")
  m = Module.new { extend SingleForwardable; def_delegators n, :size; define_singleton_method(n) { "abc" } }
  p [n, a.size, a.upcase, b.size, b.upcase, m.size]
end
class Own
  extend Forwardable
  def_delegator "self.b", :size, :one
  def_delegator :c, :size, :two
  def_delegator "@iv.itself", :size, :three
  def initialize = @iv = "iiii"
  def b = "bb"
  def c = "ccc"
  def instance_exec(*) = "own"
end
o = Own.new
p o.one, o.two, o.three
["@iv # c", " @iv ", "@iv;", "@iv\n# c", "@iv || 1", "begin; @iv; end", "'}'", "[@iv, 1]"].each do |a|
  p Class.new { extend Forwardable; def_delegator a, :size, :zz; def initialize = @iv = "iv" }.new.zz
end
class Bd < BasicObject
  extend ::Forwardable
  def_delegator :@a, :size
  def_delegator :late, :upcase
  def_delegator "@a.itself", :length
  def initialize = @a = "bo"
  def late = @a
end
p Bd.new.size, Bd.new.upcase, Bd.new.length
