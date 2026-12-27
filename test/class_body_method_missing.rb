# A call in the body of a class, a module or a Class builder block that the class method_missing takes,
# written bare or on self
def helper(x) = puts("helper #{x}")
class Base
  def self.method_missing(n, *a, &b)
    puts "mm #{n} #{a.inspect} #{b ? b.call : '-'}"
    n
  end
  def self.respond_to_missing?(n, p = false) = true
end
class Sub < Base
  puts "puts"
  p 1
  helper 2
  attr_reader :x
  private
  public
  x = reg(:a) { 5 }
  p x
  reg :b if x
  [3].each { |i| reg i }
  [4].each { self.reg _1 }
  p self.name, self.superclass
  freeze if false
  reg
end
module Mo
  def self.method_missing(n, *a) = puts("Mo #{n} #{a.inspect}")
  hello 1
  self.world
end
S = Struct.new(:v) do
  def self.method_missing(n, *a) = puts("S #{n}")
  inside
  self.other
end
class Plain
  begin
    nothing_here
  rescue NameError => e
    puts e.class
  end
end
K = Class.new(Base) do
  made :k
  self.made2
end

module Dsl
  def method_missing(n, *a) = puts("Dsl #{n} #{a.inspect}")
end
module Helpers
  extend Dsl
  reg :a
  self.reg :b
end

class Later < Base
  early
  self.early
  def self.early = puts("own early")
  early
  self.early
end

class Sg < Base
  class << self
    begin
      zed
    rescue NameError => e
      puts e.class
    end
    begin
      self.zed
    rescue NameError => e
      puts e.class
    end
  end
end
