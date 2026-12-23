# As builtin_part_unknown_method, in a program of more than one file: a
# library whose source is read hides no method, and a module's own
# `def self.model` is that module's alone.
require "shellwords"
module Writer
  def self.model(x) = x.to_s
  class << self
    def note = "module"
  end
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
fits.get(1).note = Marshal.load(Marshal.dump("from a file"))
p Report.new(fits.get(1)).depth
p Stub.new.depth
puts Writer.model(4), Writer.note
p "a b".shellsplit
p IO::Buffer.new(4).size
