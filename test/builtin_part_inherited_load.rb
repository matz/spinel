# As builtin_part_own_load: a class method load whose super runs its
# parent's is called on a constant alone, and a reopened Kernel that makes
# a method of its own private is still not a value.
module Kernel
  def shout(s) = s.upcase
  private :shout
end
class Source
  def self.load(s) = "source #{s}"
end
class Cached < Source
  def self.load(s) = super(s)
end
class Model
  def initialize(n) = @n = n
  def depth = @n
end
class Stub
  def depth = "none"
end
class Fit
  def initialize(model) = @model = model
  attr_reader :model
  attr_accessor :note
end
class Registry
  def initialize = @t = {}
  def add(h, x) = @t[h] = x
  def get(h) = @t[h]
end
class Report
  def initialize(f, alt = false) = @depth = (alt ? 5 : f.model).depth
  attr_reader :depth
end
fits = Registry.new
fits.add(1, Fit.new(Model.new(3)))
fits.get(1).note = Marshal.load(Marshal.dump("any object"))
p Report.new(fits.get(1)).depth
p Stub.new.depth
puts Cached.load("a"), shout("b")
