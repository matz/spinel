# class_variable_set stores what it is given as `@@v = x` does: a call on the
# variable then runs the method of that object's class.
class A
  def name = "a"
end
class B
  def name = "b"
  def lone = "lone"
end
class H
  @@v = A.new
  @@k = A
  @@w = nil
  def self.v = @@v
  def self.k = @@k
  def self.w = @@w
  def self.v=(x)
    H.class_variable_set("@@v", x)
  end
end
puts H.v.name
H.class_variable_set(:@@v, B.new)
puts H.v.name, H.v.lone, H.class_variable_get(:@@v).lone

# a class
class C
  def self.only(x) = p([:only, x])
  def self.name2 = "c"
end
H.class_variable_set(:@@k, C)
H.k.only(1)
puts H.k.name2

# by send, where the variable was nil, and through a method of its own
H.send(:class_variable_set, :@@w, C)
H.w.only(2)
class D
  def name = "d"
  def deep = [:deep, name]
end
H.v = D.new
puts H.v.name
p H.v.deep
H.class_eval { class_variable_set(:@@w, D.new) }
p H.w.deep

# containers hold what is stored too
class L
  @@list = [A.new]
  def self.names = @@list.map(&:name)
  def self.last = @@list.last
end
L.class_variable_set(:@@list, [A.new, D.new])
p L.names, L.last.deep

# one read from a subclass
class M < H
  def self.up = @@v
end
p M.up.deep

# and by a name known only at run time
puts H.class_variable_get(ARGV[0] || :@@v).deep.size
