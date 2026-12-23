# respond_to_missing? defined more than once, a later def under a condition the run decides or not, read by
# respond_to? and by a Method made through it, before and after each def has run.
class Foo
  def method_missing(m, *a) = m == :bar ? [:mm, *a] : super
end
def ask(x) = [x.respond_to?(:bar), x.respond_to?(:bar, true), (x.method(:bar).call(1) rescue $!.class),
              (x.public_method(:bar).call rescue $!.class)]
p ask(Foo.new)
class Foo
  def respond_to_missing?(m, priv = false) = m == :bar || super
end
p ask(Foo.new)
if ARGV.empty?
  class Foo
    def respond_to_missing?(m, priv = false) = priv
  end
end
p ask(Foo.new)

class Bar
  def method_missing(m, *a) = m == :baz ? :mm : super
  def respond_to_missing?(m, priv = false) = m == :baz || super
end
def ask2(x) = [x.respond_to?(:baz), (x.method(:baz).call rescue $!.class)]
p ask2(Bar.new)
class Bar
  def respond_to_missing?(m, priv = false) = false
end
p ask2(Bar.new)
class Bar
  def respond_to_missing?(m, priv = false) = m == :baz
end if ARGV.empty?
p ask2(Bar.new)
