# As builtin_part_unknown_method, in a program that names load and loads no
# file: a class that calls, aliases or makes private its own `load` never
# reaches Kernel's, and a reopened Kernel that hands itself on to nothing
# is not a value.
module Kernel
end
class Coder
  def load(s) = "loaded #{s}"
  def load_file(s) = self.load(s)
  def load_bare(s) = load(s)
end
class Parser
  def load(s) = "parsed #{s}"
  alias parse load
end
class Reader
  def load(s) = "read #{s}"
  private :load
  def read(s) = load(s)
end
class Store
  def self.load(s) = "stored #{s}"
  def self.fetch(s) = Store.load(s)
  private_class_method :load
  def note = "store"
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
puts Coder.new.load_file("a"), Coder.new.load_bare("b")
puts Parser.new.parse("c"), Reader.new.read("d")
puts Store.new.note
