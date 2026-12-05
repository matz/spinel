# Recv.const_get(:Name) with a literal builtin class or module name, where a
# class or module body defines the name or the receiver's name: the
# receiver's own constant, the NameError of a module's own Object, and the
# builtin Signal beside a module's own Signal, and a const_get on self
class String
  Time = 42
end
p String.const_get(:Time)
p String.const_get(:Integer)
module M
  class Object < BasicObject; end
  p((Object.const_get(:Time) rescue $!.class))
end
module N
  Signal = 42
end
p Object.const_get(:Signal), Object.const_get(:Signal).list.key?("INT"), N.const_get(:Signal)
class Foo
  def self.t = self.const_get(:Struct)
end
p Foo.t
