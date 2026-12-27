# The body of `class << self` runs with the singleton class as self: `new` there
# is CRuby's TypeError, after the arguments run, and makes no instance.
class K
  def initialize(a = 0) = puts("made #{a}")
  class << self
    begin
      new
    rescue TypeError => e
      p e.message
    end
    p((self.new(1) rescue $!.class))
    p((new((puts "arg"; 2)) rescue $!.class))
    [3].each { |v| p((new(v) rescue $!.class)) }
    p((allocate rescue $!.message))
    def make = new(4)
  end
end
class << K
  p((new rescue $!.class))
end
p K.make.class
p K.new(5).class

# a block which runs under another self, and one kept for later, send their
# new to that self
class J
  def self.build(&b) = J.new.instance_eval(&b)
  def size = 1
  class << self
    define_method(:make) { new.class }
    D = Data.define(:a) do
      def self.of = new(1).a
    end
    S = Struct.new(:a) do
      def self.of = new(2).a
    end
    C = Class.new do
      def self.of = new.class.superclass
    end
    l = -> { defined?(new) }
    p l.call, defined?(new)
    p((1..2).map { (new rescue $!.class) })
    2.times { p((allocate rescue $!.class)) }
    if true then p((new rescue $!.class)) end
    p D.of, S.of, C.of
  end
end
p J.make

# a module has no instances to refuse: its allocate is a missing name
module Mo
  class << self
    begin
      p allocate
    rescue TypeError, NameError => e
      p e.class
    end
    begin
      p self.allocate
    rescue TypeError, NameError => e
      p e.class
    end
    begin
      p new
    rescue TypeError, NameError => e
      p e.class
    end
  end
end

# self may be another's inside a block: a module's here
module Mv; end
class Holder
  Mv.module_eval do
    class << self
      begin
        allocate
      rescue TypeError, NameError => e
        p e.class <= NameError
      end
    end
  end
end

# a module of the same name as a class
class Twin; end
module Outer
  module Twin
  end
  class << Twin
    begin
      allocate
    rescue TypeError, NameError => e
      p e.class
    end
  end
end

# allocate takes no argument, and the arguments run first
class Arity
  class << (self)
    begin
      allocate(puts("pos"))
    rescue TypeError, ArgumentError => e
      p e.class, e.message
    end
    begin
      (self).allocate
    rescue TypeError, ArgumentError => e
      p e.class
    end
    two = [1, 2]
    begin
      new(*two, a: puts("key"))
    rescue TypeError => e
      p e.class
    end
    begin
      (self).new
    rescue TypeError => e
      p e.class
    end
  end
end

# a receiver of another shape is not the body's self
class Shape
  class << self
    given = true
    p (puts("effect"); String).new
    p (begin; String; end).new
    p (x = String).new
    p (String if given).new
    begin
      p ().new
    rescue NoMethodError => e
      p e.class
    end
    begin
      p((puts("then self"); self).new)
    rescue TypeError => e
      p e.class
    end
  end
end
