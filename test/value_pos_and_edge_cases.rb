# Logical `&&` left-operand and builtin `super` value-position edge cases.

# 1. inject([]) tail with `&&` must preserve falsy left operand.
def fold_and(flag)
  [1].inject([]) { |acc, i| acc << i if i.odd?; flag && acc }
end
puts fold_and(false).inspect
puts fold_and(true).inspect

# 2. method_expr_kind must not classify `x && obj.method(:f).unbind` as
#    UnboundMethod when x may evaluate to nil.
class MethodHost
  def f
    1
  end
end
obj = MethodHost.new
maybe_nil = obj.method(:f).super_method
puts (maybe_nil && obj.method(:f).unbind).class
begin
  (maybe_nil && obj.method(:f).unbind).call
rescue NoMethodError => e
  puts e.message
end

# 3. Multiple assignment from `guard && CONST_ARRAY` must treat targets as nullable.
PAIR = [7, 8]
class PairHolder
  attr_reader :a, :b
  def initialize
    @a = 1
    @b = 2
  end
  def assign(guard)
    @a, @b = guard && PAIR
  end
end
h = PairHolder.new
h.assign(nil)
puts "#{h.a.inspect},#{h.b.inspect}"
h.assign(true)
puts "#{h.a.inspect},#{h.b.inspect}"

# 4. Builtin super in a case/in arm is an answering value, not a dead super.
class SupBase
  def self.method_missing(name, *args)
    :from_mm
  end
  def self.subclasses
    case 1
    in 1
      super
    end
  end
end
class SupChild < SupBase
  def self.subclasses
    super
    :ok
  end
end
puts SupChild.subclasses.inspect
