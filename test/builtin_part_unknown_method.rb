# A value read from a Hash may be a builtin's too. No builtin value has a
# method `note=` or `model`, so a call of one on it raises there: it stores
# nothing in the Fit objects and reads nothing out of them, and Report@depth
# stays an Integer (the infer-test checks the field).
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
# ...where the program can make no such method; the receiver that is no Fit
# raises
x = ARGV.empty? ? 5 : Fit.new(nil)
begin
  x.model
rescue NoMethodError => e
  puts e.message
end

# An accessor named as one of the methods that take a method's name is a plain
# read: it hands on no name.
class Request
  attr_reader :method
  def initialize(method) = @method = method
end
puts Request.new("GET").method
