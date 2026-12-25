# class_eval(&block) in a program with a def in a `Module.new do ... end`:
# that block is the module's, though the program defines a `new` of its own
class Module
  def shout = name.upcase
end
class CepBase
  def self.new(*args) = super
  def self.helpers(&block)
    class_eval(&block) if block_given?
    self
  end
end
CepGreeter = Module.new do
  def hi = "hi"
end
CepPoint = Struct.new(:x) do
  def dbl = x * 2
end
CepKid = Class.new(CepBase) do
  def hi = "kid"
end
class CepApp < CepBase
  include CepGreeter
  helpers
  helpers { @tag = 1 }
  def self.tag = @tag
end
puts CepApp.new.hi, CepApp.tag, CepApp.shout
puts CepPoint.new(4).dbl, CepKid.new.hi
puts CepKid.helpers { @tag = 2 }.name
