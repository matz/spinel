# A top-level class_eval or module_eval block on a class or module of the
# program that holds definitions beside other statements runs where the
# call stands, with self the class, and its definitions reopen the class.
class K
  def hi = "hi #{@n}"
end
$g = 0
K.class_eval do
  $g = 1
  attr_accessor :n
  puts "in #{self} #{name}"
  def bye = "bye"
  private
  def sec = 1
  @civ = 5
  def self.civ = @civ
end
k = K.new
k.n = 3
p $g, k.hi, k.bye, K.civ, k.respond_to?(:sec)
X = "top"
class Base
  def self.register(n) = (@reg ||= []) << n
  def self.reg = @reg
end
class K2 < Base
  def self.setup(v) = (@setup = v)
  def self.setup_val = @setup
end
module Greet
  def self.hello = "hello"
end
module Mix
  def mixed = "mixed #{self.class}"
end
puts "before"
K2.class_eval do
  puts "running in #{self}"
  setup 7
  register :a
  register :b
  include Mix
  attr_reader :r
  define_method(:init_r) { @r = X }
  [1, 2].each { |i| register i }
  if $DEBUG
    puts "never"
  end
  def from_eval = "from_eval #{X}"
end
puts "after"
Greet.module_eval do
  puts "module #{name}"
  def self.bye = "bye"
end
k2 = K2.new
k2.init_r
p K2.setup_val, K2.reg, k2.mixed, k2.r, k2.from_eval, Greet.bye, K2.include?(Mix)
