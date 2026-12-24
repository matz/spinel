# a boxed Range's ivar write beside a reopened Time that reads an ivar of the same name
class Range
  def m = (@a = 1)
end
class Time
  def seen = @a
end
[(1..2), (1.5..2.5)].each do |r|
  begin
    r.m
  rescue FrozenError => e
    puts e.message
  end
end
p Time.at(0).seen

# a write whose name is never read elsewhere is dropped on a dup'ed Range, so a memo computes again
class Range
  def total = @total ||= first.to_s
  def set_w = (@v = 6; :ok)
  attr_accessor :w
end
d = [(1.0..2.0).dup, (1..2)][0]
p d.total, d.total, d.set_w, d.w = 6
s = [("a".."b")].map(&:dup)[0]
p s.total
