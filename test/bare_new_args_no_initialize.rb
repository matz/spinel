# a bare `new` in a class method, of a class whose chain defines no
# initialize: an argument is an ArgumentError, raised once the arguments ran
class Plain
  def self.make(s) = new(s)
  def self.local(s)
    x = new(s)
    x
  end
  def self.on_self(s) = self.new(s)
  def self.keyword(k) = new(k: k)
  def self.effect = new((puts "one"; 1), (puts "two"; 2))
  def self.splat(a) = new(*a)
  def self.none = new
  def hi = "hi"
end

class Base
  def self.make(s) = new(s)
  def hi = "base"
end
class Takes < Base
  def initialize(s) = @s = s
  def hi = "takes #{@s}"
end
class Bare < Base
  def hi = "bare"
end

def try
  puts yield.hi
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

try { Plain.make("a") }
try { Plain.local("a") }
try { Plain.on_self("a") }
try { Plain.keyword(1) }
try { Plain.effect }
try { Plain.splat([1, 2, 3]) }
try { Plain.splat([]) }
try { Plain.none }
try { Base.make("b") }
try { Takes.make("b") }
try { Bare.make("b") }
[Base, Takes, Bare].each { |k| try { k.make("c") } }
