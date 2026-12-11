# A block that may break wraps an each: when no break is taken, the call
# answers its receiver. The receiver is evaluated once and that value is
# answered, so a literal's parts run their side effects once, and a block
# that rebinds the variable the receiver reads does not change the answer.
r = (p(1)..p(2)).each { |i| break 7 if i > 10 }
p r
p([p(3)].each { |v| break if v > 10 })
p({p(4) => 5}.each { |k, v| break if v > 10 })
a = 1
p((a..3).each { |i| a = 9; break if i > 10 })
x = [1]
p(x.each { |v| x = [2]; break if v > 10 })
@y = [5]
p(@y.each { |v| @y = [6]; break if v > 10 })
$z = {k: 1}
p($z.each { |k, v| $z = {}; break if v > 10 })
p((1..2).each { |i| break :br if i > 1 })
p([1, 2].each { |v| break if v > 10 })
class R < Range
end
r = R.new(1, 3)
p(r.each { |v| r = R.new(7, 8); break if v > 10 })
def mk = R.new(p(1), 3)
p(mk.each { |v| break if v > 10 })
p(mk.each { |v| break v * 2 if v > 1 })
