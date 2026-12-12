# A singleton method defined on Kernel after a call: the call before the def is the builtin's, the call after it the def.
def fmt = Kernel.format("%d-%s", 1, "a")
def rnd = Kernel.rand(1)
def conv(s) = [Kernel.Integer(s), "t"].first
def each_fmt = [1, 2].map { |i| Kernel.format("%d", i) }
def thrown = catch(:t) { Kernel.throw(:t, 5); :fell }
def out = Kernel.puts("hi")

p fmt, rnd, conv("3"), each_fmt, thrown, out

module Kernel
  def self.format(*a) = "own"
  def self.rand(*a) = 42
  def self.Integer(*a) = "own"
  def self.throw(*a) = :own_throw
  def self.puts(*a) = (print "own:", a.inspect, "\n"; :own)
end

p fmt, rnd, conv("4"), each_fmt, thrown, out
p format("%d", 2)
puts "bare"

# a name Kernel's singleton lacks raises until it is defined
def newname = Kernel.zz
def known = [Kernel.respond_to?(:zz), Kernel.respond_to?(:format)]
p (newname rescue $!.class), known
module Kernel
  def self.zz = 1
end
p newname, known
