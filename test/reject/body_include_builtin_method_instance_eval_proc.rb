# A proc made in a reopened Array method runs with Foo as self:
# its include is a mixin into Foo, which the class table cannot hold.
class Foo; def <=>(o) = 0; end
class Array
  def mix
    pr = proc { include Comparable }
    Foo.instance_eval(&pr)
  end
end
[].mix; p(Foo.new == Foo.new)
