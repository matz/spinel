# respond_to_missing? defined in a module that is first opened under a run-time condition
if !ARGV.any? then module Dyn
end end
class Baz
  include Dyn
end
def ask(x) = x.respond_to?(:bar)
p ask(Baz.new)
module Dyn
  def respond_to_missing?(m, priv = false) = m == :bar
end
p ask(Baz.new), Baz.new.respond_to?(:bar), Baz.new.respond_to?(:nope)
n = "bar"
p Baz.new.respond_to?(n), Baz.new.respond_to?(:bar, true)
module Dyn
  remove_method :respond_to_missing?
end
p ask(Baz.new)

if !ARGV.any? then module Two
end else nil end
class Bax
  include Two
end
def ask_two(x) = x.respond_to?(:bar)
module Two
  def respond_to_missing?(m, priv = false) = m == :bar
end
p ask_two(Bax.new)
