# A to_s or inspect of Object's reopening supers into Kernel's, also behind
# a module prepended to Object.
class Object
  def to_s = "O:" + super
  def inspect = "I:" + super
end
class Foo; def initialize; @a = 1; end; end
p Object.new.to_s[0, 11], Foo.new.to_s[0, 8], Foo.new.inspect.sub(/0x\h+/, "XX")
p "str".to_s, 5.to_s, nil.to_s, :a.to_s, [1].to_s, [Foo.new].inspect.sub(/0x\h+/, "XX")
module P; def to_s = "P:" + super; end
class Object; prepend P; end
p Foo.new.to_s[0, 12]
