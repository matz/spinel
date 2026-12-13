# Time#+ and Time#- replaced through an alias of the builtin:
# alias_method :plus_without_double, :+ and then alias_method :+,
# :plus_with_double. plus_without_double calls the builtin + with a boxed
# operand, and `+` on a boxed Time calls plus_with_double once.
class Time
  def plus_with_double(other) = plus_without_double(other * 2)
  alias_method :plus_without_double, :+
  alias_method :+, :plus_with_double
  def minus_with_half(other) = minus_without_half(other / 2)
  alias_method :minus_without_half, :-
  alias_method :-, :minus_with_half
end

t = Time.at(0).utc
n = [5, "s"].first
m = [8, "s"].first
p (t + 5).to_i, (t + n).to_i, t.plus_without_double(n).to_i
p (t - 8).to_i, (t - m).to_i, t.minus_without_half(m).to_i
bx = [t, 1].first
p (bx + n).to_i, (bx - m).to_i
p [bx, 1].map { |x| x + 1 }.first.to_i
