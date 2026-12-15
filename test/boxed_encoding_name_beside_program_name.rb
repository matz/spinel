# `x.encoding.name` on a value of mixed classes: a String's Encoding answers
# its name, and a program object whose encoding answers an object of the
# program runs that object's own name. The call was read as Encoding#name
# for every value, its C String a bare char pointer where a String was
# wanted (a C build error in an interpolation), and a program object's name
# was never called.
class W
  def initialize(v)
    @v = v
  end

  def encoding = @v
  def name = "n"
end

def g(input)
  "bad #{input.encoding.name}"
end

def h(input) = input.encoding.name

[W.new(W.new(1)), "str", 3, "\xE9".b].each do |a|
  puts g(a)
  p h(a)
rescue NoMethodError => e
  puts "err #{e.message}"
end
