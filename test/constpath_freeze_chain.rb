class A; BUF = +"aa bb"; end
class B; BUF = +"cc dd"; end
$n = 0
def which
  $n += 1
  puts "which #{$n}"
  [A, B][($n - 1) % 2]
end
p which::BUF.freeze.frozen?
p A::BUF.frozen?
