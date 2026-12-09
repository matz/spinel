# A singleton method of Module (`def self.name` in a `class Module`) is
# Module's own: a builtin class or module, a class of the program's and a
# class known only at run time keep their name, to_s and inspect.
class Module
  def self.name = "only-module"
  def self.to_s = "only-module-s"
  def self.inspect = "only-module-i"
end
p 1.class.name
p Integer.name, Comparable.name
k = [String, Integer][ARGV.size]
p k.name
puts k.to_s, k.inspect
m = [Comparable, String][ARGV.size]
puts m.to_s, m.inspect
puts Integer, Comparable
p Integer, Comparable
p Module.name
puts Module
class Foo; end
p Foo.name, Foo.new.class.name
