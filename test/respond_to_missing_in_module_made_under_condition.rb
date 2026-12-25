if !ARGV.any? then module Dyn
end else nil end
class Baz
  include Dyn
end
def lit(x) = x.respond_to?(:bar)
module Dyn
  def respond_to_missing?(m, priv = false) = m == :bar
end
p lit(Baz.new)
p lit(Object.new)
p Baz.new.respond_to?(:bar)
