# --emit-rbs declares the program's own methods named like the compiler's
# helpers (`__int_`, `__flt_`, `__cmp_`, `__mon_`, `__enum`), and none of the
# helpers the prelude gives gcd, between? and any? here.
class Money
  include Comparable
  def initialize(c) = @cents = c
  def __int_cents = @cents
  def __flt_rate = 1.5
  def __cmp_key = @cents
  def __mon_day = 3
  def __enum_parts = [@cents / 100, @cents % 100]
  def <=>(o) = __cmp_key <=> o.__cmp_key
end
def __int_twice(x) = x * 2
m = Money.new(250)
p m.__int_cents, m.__flt_rate, m.__cmp_key, m.__mon_day, m.__enum_parts
p m.between?(Money.new(1), Money.new(999)), __int_twice(4)
p 12.gcd(8), [1, 2].any? { |x| x > 1 }
