# a block with optional or keyword parameters that class_exec or module_exec
# runs on a class held in a variable
class P; @c = 2; def self.l = "P"; end
class Q; @c = 3; def self.l = "Q"; end
[P].each { |c| c.class_exec { |x = 1| p x } }
[P, Q].each { |c| c.class_exec { |x = 1| p x } }
x = [P, 1].first
x.class_exec { |x = 1| p x }
[P].each { |c| c.class_exec { |k: 1| p k } }
[P, Q].each { |c| p c.class_exec { |x = 1| [x, l, self] } }
[P, Q].each { |c| p c.module_exec(5) { |a, x = 1| [a, x, name] } }
def run(k) = k.class_exec { |v = 7| [v, name] }
p run(P), run(Q)
p((run(3) rescue [$!.class, $!.name]))
p((run(nil) rescue $!.class))
y = [1, P].first
p((y.class_exec(2) { |a, b = 3| [a, b] } rescue [$!.class, $!.message]))
@k = P
p @k.class_exec { |x = 2| [x, name] }
