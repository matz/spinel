# A builtin class the program reopens with a class method of its own, held in a variable: the program's method runs.
class Regexp
  def self.compile(*a, **o) = [:compile, a, o]
  def self.new(a, b = a, k: 0) = [:new, a, b, k]
end
module Speed
  def linear_time?(*a, **o) = [:linear, a, o]
end
class Regexp
  class << self
    prepend Speed
  end
end
class Complex
  class << self
    def rect(*a) = [:rect, a]
  end
  def self.polar(a, b = 0) = "polar #{a} #{b}"
end
class Fiber
  def self.new(a = 1) = [:fiber, a, yield(a)]
end
class Own
  def self.compile(*a, **o) = [:own, a, o]
  def self.rect(a, b) = [:own, a, b]
  def self.sqrt(x) = [:own, x]
  def initialize(*a, **o, &b) = @a = [a, o, b&.call(2)]
  attr_reader :a
end
module Math; end

$k = Regexp
p $k.compile("a", timeout: 1), $k.compile("a"), $k.linear_time?("a", timeout: 1)
p $k.new("a"), $k.new("a", k: 3), $k.new(*["a", "b"])

def comp(k) = k.compile("a", timeout: 1)
p comp(Regexp), comp(Own)
def rect(k) = k.rect(1, 2)
p rect(Complex), rect(Own)
c = Complex
p c.rect(3, 4), c.polar(3), Complex.polar(5, 6)

def make(k) = k.new("a", k: 1)
p make(Regexp), make(Own).a
def bad(k) = k.new
p((bad(Regexp) rescue $!.message), bad(Own).a)
def walk(k) = k.new(3) { |x| x + 1 }
p walk(Fiber), walk(Own).a
ks = [Fiber, Regexp, 1]
p ks[0].new(4) { |x| x * 2 }, ks[1].new("b", "c")

# A module prepended to the singleton class, for a class held in an element or a block's parameter.
module Lucky
  def rand(*a) = [:own, a]
end
class Random
  singleton_class.prepend Lucky
end
module Maker
  def new(*a, &b) = [:own, a, b&.call]
end
class Array
  singleton_class.prepend Maker
end
class Thread
  singleton_class.prepend Maker
end
p [Random, 5][ARGV.size].rand(1), [Array].map { |k| k.new(2, 0) }
def go(k) = k.new { 5 }
p go(Thread)

# A module the program reopens, beside a class with the same class method.
def root(k) = k.sqrt(4)
p root(Math), root(Own)

# A splat's operand runs ahead of the NoMethodError.
$s = String
begin
  $s.at(*(puts "arg"; [0]))
rescue NoMethodError => e
  p e.class
end

# A private new of the program's own, and one it made private.
class Hash
  def self.new(*a) = [:own, a]
  private_class_method :new
end
class Proc
  private_class_method :new
end
def fresh(k) = k.new { 1 }
[Hash, Proc].each { |k| fresh(k) rescue p $!.message }
$h = Hash
($h.new(1) rescue p $!.message)
p $h.send(:new, 1)
