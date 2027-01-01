# A splat to a method that a class of the program has with a rest, on a value
# that may be a core class or an Array: the program's method takes the list
# whole, the builtin takes its elements as arguments.
require "tmpdir"

class Lines
  def readlines(*a) = [:own, a]
  def self.join(*a) = [:own_join, a]
end

def go(t, m, *a, **kw, &b) = t.__send__(m, *a, **kw, &b)
def glue(t, a) = t.join(*a)
def err
  yield
rescue ArgumentError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end

path = File.join(Dir.tmpdir, "spinel_core_class_send_#{$$}.txt")
File.write(path, "a\nb\n")
name = (ARGV[0] || "readlines").to_sym
p go(Lines.new, name, 1, 2)
p go(IO, name, path)
p go([1, 2], (ARGV[1] || "first").to_sym, 1)
File.delete(path)

p glue(Lines, [1]), glue(Lines, (1..12).to_a)
p glue(["a", "b"], ["-"]), glue(["a", "b"], []), glue(["a", ["b", 1]], [nil])
err { glue(["a"], ["-", "+"]) }
err { glue(["a"], (1..12).to_a) }
err { glue({ a: 1 }, (1..12).to_a) }
