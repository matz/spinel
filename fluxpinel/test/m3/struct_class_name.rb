# Struct.new("Name", :a): the class is the constant Name of Struct, or of
# the subclass of Struct that takes the call.
def t
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

s = Struct.new("Pnt", :x, :y) { def sum = x + y }
p s, s.name, Struct::Pnt.equal?(s), s.superclass
p s.new(1, 2), s.new(3, 4).sum
p Struct.new("NoMembers").members
p Struct.new("Kw", :a, keyword_init: true).new(a: 1)
p Marshal.load(Marshal.dump(Struct::Kw.new(a: 2)))

class Base < Struct; end
p Base.new("Row", :id).new(7), Base.constants(false), Base::Row.superclass

class Name
  def to_str = "Converted"
end
p Struct.new(Name.new, :a)

t { Struct.new("lower", :a) }
t { Struct.new("", :a) }
t { Struct.new("A::B", :a) }
t { Struct.new(123, :a) }
t { Struct.new("Dup", :a, :a) }
p Struct.constants.include?(:Dup)

# a Symbol or nil comes first: a class with no name
p Struct.new(:a).name, Struct.new(nil, "b").members
