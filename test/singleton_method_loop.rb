# define_singleton_method with a name built in a loop over literals or a constant, in a class or module body
class Temp
  UNITS = { c: 273, k: 0 }.freeze
  LEVELS = %i[debug info].freeze

  attr_reader :k
  def initialize(k) = @k = k

  UNITS.each do |u, off|
    define_method(:"to_#{u}") { @k - off }
    define_singleton_method(:"from_#{u}") { |v| new(v + off) }
  end

  LEVELS.each_with_index do |l, i|
    define_singleton_method(l) { |m| log(i, l, m) }
    define_singleton_method(:"#{l}?") { i >= 1 }
  end
  def self.log(i, l, m) = "#{i} #{l} #{m}"
end
p Temp.from_c(25).k, Temp.from_k(5).to_c, Temp.from_c(1).to_k
p Temp.debug("x"), Temp.info("y"), Temp.debug?, Temp.info?

# on self, inherited, and overridden with super
class Base
  %w[a b].each_with_index { |n, i| self.define_singleton_method(n) { i } }
  p a, b
end
class Sub < Base
  def self.b = super + 10
end
p Sub.a, Sub.b, Base.b, Base.singleton_methods.sort, Base.respond_to?(:a)

# the methods are there from the loop on, with every kind of parameter
class Late
  p respond_to?(:x)
  [:x, :y].each do |n|
    define_singleton_method(n) { |*a, k: 1, &b| [n, a, k, b&.call] }
  end
  p respond_to?(:x)
end
p Late.x(1, k: 2) { 3 }, Late.y

# a lambda of the table, and an instance variable of the class
module Ops
  TABLE = { inc: ->(v) { v + 1 }, dbl: ->(v) { v * 2 } }.freeze
  @count = 0
  TABLE.each do |name, fn|
    define_singleton_method("do_#{name}") { |v| @count += 1; fn.(v) }
  end
  def self.count = @count
end
p Ops.do_inc(4), Ops.do_dbl(4), Ops.count

# the last of a name given twice
class Twice
  [1, 2].each { |n| define_singleton_method(:same) { n } }
end
p Twice.same

# A define_method of the program's own is given the String as written
class OwnDefiner
  def self.define_method(name, &block)
    p [name, name.class]
  end
  [1, 2].each { |i| define_method("m#{i}") {} }
end

# ...also where an alias_method gives it
class AliasDefiner
  class << self
    def record(name, &block) = p([name, name.class])
    alias_method :define_method, :record
  end
  [1, 2].each { |i| define_method("n#{i}") {} }
end
