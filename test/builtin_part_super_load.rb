# The other side of builtin_part_own_load: a class's own `load` that calls
# super runs Kernel's, so a call that finds it may still load a file, and
# a method no builtin value has keeps the receiver's builtin part loaded.
class Coder
  def load(s) = s ? s : super(s)
  def load_file(s) = self.load(s)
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
puts Coder.new.load_file("a")
