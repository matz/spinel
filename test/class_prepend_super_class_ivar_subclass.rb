# A module prepended to Class whose method calls super into a method of the
# reopened Class that writes a class-level instance variable: a class whose
# superclass is the program's reaches that method too, with its own ivar.
module F
  def desc
    [:f, super]
  end
end
class Class
  def desc
    @h = (@h || 0) + 1
    [name, @h]
  end
  prepend F
end
class P; end
class Foo < P; end
class Bar < Foo; end
p Foo.desc
p P.desc
p Foo.desc
p Bar.desc
p String.desc
p [Foo, P, Bar].map { |k| k.instance_variable_get(:@h) }
