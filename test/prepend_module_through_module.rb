module A; end
module B; include A; end
module C; include B; end
class L; prepend C; end
class M; prepend B; end
x = L.new
p x.is_a?(A), A === x, x.is_a?(B), x.is_a?(C)
p L.ancestors.take(5)
p L.include?(A), L < A, L <= B
p M.new.is_a?(A), M.ancestors.take(3)
case x when A then puts "when A" else puts "no" end
begin; raise "x"; rescue A, StandardError => e; puts "r"; end
