# A reopened Module's name, to_s and inspect answer for a builtin class or
# module (Integer, Comparable) as they do for the program's own classes:
# called on the constant, on a value that holds it, on `.class`, and where
# the class is printed or interpolated.
class Module
  def name = "renamed"
  def to_s = "S"
  def inspect = "I"
  def hello = "hi #{self}"
end
class T; end
module Mine; end

p Integer.name
p Comparable.name
p T.name
x = Integer
p x.name
p 1.class.name
p [1, "a", :s].map { |v| v.class.name }
p [Integer, Comparable].map(&:name)
p ArgumentError.name

m = [Comparable, Kernel][ARGV.size]
p m.name
p m.hello
u = [Mine, Comparable][ARGV.size]
p u.hello
k = [Integer, String][ARGV.size]
p k.hello

p Integer.to_s
p Integer.inspect
p Integer
puts Comparable
puts "#{String}"
p [Integer, T]
p Integer.hello
p Comparable.hello
