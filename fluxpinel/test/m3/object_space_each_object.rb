# ObjectSpace.each_object over the classes and modules.
# Enumerate before referencing a nested builtin by its constant.
names = ObjectSpace.each_object(Class).map(&:name)
p names.count("Math::DomainError"), names.count("Process::Status"), names.count("Process::Tms")
p names.count("File::Stat"), names.count("Thread::Mutex"), names.count("Socket::Option")
require "socket"
p ObjectSpace.each_object(Class).count { |c| c.name == "Socket::Option" }

class A; end
class B < A; end
module M; end

p ObjectSpace.each_object(Class).include?(B), ObjectSpace.each_object(Module).include?(M)
p ObjectSpace.each_object(Class).include?(M), ObjectSpace.each_object(Module).include?(B)
p ObjectSpace.each_object(Class).include?(String), ObjectSpace.each_object(Module).include?(Kernel)

# a singleton class: the class and its subclasses
p ObjectSpace.each_object(A.singleton_class).sort_by(&:name)

# the count, with a block; a break; an Enumerator with no block
n = 0
p ObjectSpace.each_object(Class) { n += 1 } == n
p ObjectSpace.each_object(Class) { break :left }
e = ObjectSpace.each_object(Module)
all = e.to_a
p e.class, e.size, all.uniq.size == all.size

# a class that the block makes
i = 0
ObjectSpace.each_object(Class) { Class.new if (i += 1) < 5 }
p i > 5

# an anonymous class, and a singleton class
k = Class.new(A)
p ObjectSpace.each_object(Class).any? { |c| c.equal?(k) }
p ObjectSpace.each_object(Class).include?(A.singleton_class)

class Special < Module; end
s = Special.new
p ObjectSpace.each_object(Special).to_a == [s]

p ObjectSpace.respond_to?(:each_object)
[["x"], [nil], [Class, 2]].each do |args|
  ObjectSpace.each_object(*args) {}
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
