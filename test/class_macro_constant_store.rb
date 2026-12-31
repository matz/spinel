# a macro's loop stores into a constant's Hash by index beside the methods it makes
class Reg
  TABLE = {}
  @seen = []
  def self.on(*names, kind: :none)
    names.each do |n|
      TABLE[n] = "on_#{n}"
      define_method("on_#{n}") { [n, kind] }
    end
  end
  on :a, :b
  on :c, kind: :last
  on :a, kind: :again
end
r = Reg.new
p r.on_a, r.on_b, r.on_c, Reg::TABLE

# through a module's method, in the class that extends it
module Lib
  TABLE = {}
  def on(*names)
    names.each do |n|
      Lib::TABLE[n] = name
      define_method("u_#{n}") { n }
    end
  end
end
class A
  extend Lib
  on :a, :b
end
class B
  extend Lib
  on :c
end
p A.new.u_a, B.new.u_c, Lib::TABLE

# a []= of the program's runs once a store, in order
class Log
  attr_reader :all
  def initialize = @all = []
  def []=(k, v)
    puts "store #{k}"
    @all << [k, v]
  end
end
class Logged
  LOG = Log.new
  class << self
    def on(*names)
      names.each { |n| LOG[n] = n.to_s; define_method("m_#{n}") { n } }
    end
  end
  on :a, :b
end
p Logged.new.m_a, Logged.new.m_b, Logged::LOG.all
