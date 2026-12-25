# A pattern that binds a boxed subject to the `**x` of a method with a bare
# super, which passes the `**x` on: its slot stays a Hash's, and the C used to
# fail to compile. Binding a local of another name compiles.
# spinel: reject-subclass: a pattern that binds a parameter to a value of another type
class A
  def f(y, **x) = p([:sup, y, x])
end
class B < A
  def f(y, **x)
    case y
    in String => x then p x
    else 1
    end
    super
  end
end
B.new.f(5, k: 1)
B.new.f("str", k: 1)
