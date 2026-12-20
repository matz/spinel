# `scope::C[i] = v` whose value is used runs the scope expression once,
# also where the index and the right-hand side have effects of their own.
class A; BUF = +"aa"; end
class B; BUF = +"bb"; end
$n = 0
def pick = (puts "pick"; ($n += 1) == 1 ? A : B)
p(pick::BUF[(puts "i"; 0)] = (puts "v"; "Z"))
p A::BUF, B::BUF
$n = 0
x = (pick::BUF[(puts "i"; 1)] = (puts "v"; "Y"))
p x, A::BUF, B::BUF
class C; L = [1, 2] if ARGV.empty?; end
def pc = (puts "pc"; C)
p(pc::L[(puts "i"; 0)] = (puts "v"; 9))
p C::L
