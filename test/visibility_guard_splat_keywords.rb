# A call an inherited word guards reads its one splat, beside plain keywords,
# after the positionals that follow it, as a call with no guard does: what a
# pop left is spread. Beside a keyword that is more than a read, or with no
# keyword, the splat is copied where it stands.
class Base
  private def all(*a, k: 0) = [a, {k: k}]
  private def pos(*a) = a
end
class S < Base
  def self.open! = public(:all, :pos)
end
S.open! if ARGV.empty?
def two = 2
b = [1, 2]
p S.new.all(*b, b.pop, k: 5)
b = [1, 2]
k = 6
p S.new.all(*b, b.pop, k: k)
b = [1, 2]
p S.new.all(*b, b.pop, **{k: 7})
b = [1, 2]
h = {k: 8}
p S.new.all(*b, b.pop, **h)
b = [1, 2]
p S.new.all(*b, b.pop, k: two)
b = [1, 2]
p S.new.pos(*b, b.pop)
b = [1, 2]
p S.new.all(*b, (b << 3; 4), k: 9)
