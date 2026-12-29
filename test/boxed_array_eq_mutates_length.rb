# Boxed array equality checks both lengths after each element compare.
$lhs = nil
$rhs = nil
$op = :pop_rhs

class Time
  def ==(o)
    case $op
    when :pop_rhs
      $rhs.pop
    when :push_rhs
      $rhs.push(9)
    when :pop_lhs
      $lhs.pop
    when :pop_both
      $lhs.pop
      $rhs.pop
    end
    o.is_a?(Time)
  end
end

t1 = Time.utc(2020, 1, 1)
t2 = Time.utc(2021, 1, 1)

[:pop_rhs, :push_rhs, :pop_lhs, :pop_both].each do |op|
  $op = op
  x = [t1, 1]
  y = [t2, 2]
  $lhs = x
  $rhs = y
  p [op, [x, "s"] == [y, "s"], x.length, y.length]
end

$op = :pop_rhs
x = [t1, 1]
y = [t2, 2]
$lhs = x
$rhs = y
p [:hash, ({ k: x } == { k: y }), x.length, y.length]
