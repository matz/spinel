# remove_instance_variable on a receiver the compiler holds boxed: the
# elements of an Array literal a block walks.
class A
  def initialize = (@a = 1; @b = 2; @c = 3)
  def again = (@a = 9)
end
[A.new, A.new].each { |o| o.remove_instance_variable(:@a); o.again; p o.instance_variables }
h = {x: A.new}
h.each_value { |o| p o.remove_instance_variable(:@b); p o.instance_variables }
[A.new].map { |o| o.remove_instance_variable(:@c) }.each { |v| p v }
begin
  [A.new].each { |q| q.remove_instance_variable(:@zz) }
rescue NameError => e
  p e.class
end

# a receiver the analysis cannot bound: the ivar is gone afterwards
class U
  def initialize(i) = (@s = "s#{i}"; @f = i * 1.5; @n = i)
end
class V
  def initialize(i) = (@s = "b#{i}"; @f = i + 0.25)
end
os = (1..2).map { |i| i.even? ? U.new(i) : V.new(i) }
os.each { |o| p o.remove_instance_variable(:@s); p o.instance_variables, o.instance_variable_defined?(:@s) }
os.each { |o| begin; o.remove_instance_variable(:@s); rescue NameError => e; p e.message; end }

# receivers that are no program object
[A.new, nil, 1, "x", +"y", [], {k: 1}].each do |o|
  begin
    p o.remove_instance_variable(:@a)
  rescue => e
    p [e.class, e.message.sub(/0x\h+/, "0x")]
  end
end
s = +"z"
s.instance_variable_set(:@a, 5)
p [s, A.new].map { |o| o.remove_instance_variable(:@a) }, s.instance_variable_defined?(:@a)

# an exception, and an object whose class keeps a table of computed names
class E < StandardError
  def initialize = (@a = 1; @b = 2; super("e"))
end
class C
  def initialize = (@x = 1)
  def put(n) = instance_variable_set("@#{n}", 2)
end
class D
  def initialize = (@y = 1; @x = 0)
end
begin; raise E; rescue => e; p e.remove_instance_variable(:@a), e.instance_variables; end
c = C.new
c.put("w")
[c, D.new].each { |o| p o.remove_instance_variable(:@x), o.instance_variables }

# a frozen object keeps the names a computed set gave it
fz = C.new
fz.put("w")
fz.freeze
[fz].each do |o|
  begin; o.remove_instance_variable(:@w); rescue => e; p e.class; end
end
p fz.instance_variables

# a name that is no instance variable name, or a long one, on a boxed receiver
[C.new, 1].each do |o|
  begin; o.remove_instance_variable('@x"'); rescue => e; p [e.class, e.message[0, 60]]; end
  begin; o.remove_instance_variable("x"); rescue => e; p [e.class, e.message[0, 60]]; end
  begin; o.remove_instance_variable(:"@a-b"); rescue => e; p [e.class, e.message[0, 60]]; end
  begin; o.remove_instance_variable(:@aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa); rescue => e; p [e.class, e.message[0, 60]]; end
end
