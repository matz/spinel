# `r.is_a?(Integer) || r.is_a?(Float)` of a Regexp `r` is false both ways: its arm, whose `r - d.value` answers boxed, is no return of the D slot
class D
  def initialize(s) = @s = s
  def value = @s
  def -(o) = D.new(@s - o)
  def self.sub(r, d)
    if r.is_a?(Integer) || r.is_a?(Float)
      r - d.value
    elsif r.is_a?(D)
      new(1)
    end
  end
end
D.sub(/x/, "") if ARGV.size > 5
p :ok
