# A class macro whose define_method keeps the macro's argument, reached only by
# guesses (a send of a name known at run time, a call on a value of any class),
# in a program that defines a method of the macro's name twice. The second
# definition, even in a class of its own, made each guess count as a call, and
# the program was refused.
class Base
  def self.options(opts)
    define_method(:options) { super().merge(opts) }
  end

  def options = { b: 1 }
end

class Mid < Base
  options a: 1
end

class Sub < Mid
  options c: 1
end

class Other
  def options = :first
  def options = :second
end

class Proxy
  def initialize(target) = @target = target
  def method_missing(name, *args, &blk) = @target.__send__(name, *args, &blk)
  def respond_to_missing?(*) = true
end

[Base, Mid, Sub, Other].each { |k| p k.new.options }
p Proxy.new(Sub).name
p Proxy.new(Other.new).options

# Class methods with two versions, called on a value: the later one runs, and
# a wrong count raises.
class One
  def self.go(x) = [:old, x]
  def self.go(x) = [:one, x]
end

class Two < One
  def self.go(x) = super + [:two]
end

[One, Two].each do |k|
  p k.go(1)
  begin
    k.go
  rescue ArgumentError => e
    puts e.message
  end
end
