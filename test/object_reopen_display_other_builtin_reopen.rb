# A reopened builtin's own inspect (String#inspect here) does not take a subclass of another builtin
# (A < Array) away from its builtin's inspect when Object's inspect is reopened too.
class Object
  def inspect; "OBJ"; end
end
class String
  def inspect; "STR"; end
end
class A < Array; end
a = A.new; a << 1
p a
p [a]
puts a.inspect
puts "#{a.inspect}"
p "x"
p Object.new
