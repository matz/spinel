# --rbs reads `A::Box` and a top-level `A_Box` as two classes: joined with
# `_`, both were `A_Box`, and the read-back of this program's own --emit-rbs
# refused it as declaring A_Box#initialize twice.
class A_Box
  def initialize = @s = "top"
  def s = @s
end
module A
  class Box
    def initialize = @n = 42
    def n = @n
  end
end
p A::Box.new.n, A_Box.new.s
