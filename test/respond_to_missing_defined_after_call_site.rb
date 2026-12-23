# respond_to_missing? defined after a method that asks respond_to? has run once:
# the calls before the def answer Kernel's false, the ones after it ask the def.
class Foo
  def ask(n) = respond_to?(n)
  def ask_all = respond_to?(:qux, true)
end
class Bar < Foo
end
module Dyn
end
class Baz
  include Dyn
end
def lit(x) = x.respond_to?(:bar)
def by_name(x, s) = x.respond_to?(s)
def by_send(x) = x.send(:respond_to_missing?, :bar, false)
def row = [lit(Foo.new), lit(Bar.new), by_name(Foo.new, "bar"), Foo.new.ask(:bar), Foo.new.ask(:zz),
           Foo.new.ask_all, lit(Baz.new), by_send(Foo.new)]
p row
class Foo
  def respond_to_missing?(m, priv = false) = m != :zz && (priv || m == :bar)
end
module Dyn
  def respond_to_missing?(m, priv = false) = m == :bar
end
p row
p [lit(Object.new), lit(1), lit("s")]
