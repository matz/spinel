# A call with a block reaches a subclass's override of a top-level def.
def twice(&b)
  yield 1; yield 2
end
def kept(&b)
  b.call(4)
end
def counted(k: 3, &b) = b.call(k)
class Shape
  def draw
    sum = 0
    r = twice { |x| sum += x; next sum * 10 }
    [sum, r]
  end
  def stop = twice { |x| break [:stop, x] }
  def leave
    twice { |x| return [:leave, x] }
    :never
  end
  def pass(&blk) = self.twice(&blk)
  def pick(flag, &blk) = flag ? twice(&blk) : 0
  def nested = [1, 2].map { |n| kept { |x| x * n } }
  def keyed = counted { |x| x + 1 }
end
class Square < Shape
  def twice(&b)
    [yield(7), :square]
  end
  def kept(&b) = b.call(5)
  def counted(k: 8, &b) = b.call(k) * 100
end
class Loud < Shape
  def twice(&b)
    yield 20
    yield 30
  end
  def kept = 11
end
[Shape, Square, Loud].each do |k|
  s = k.new
  p k, s.draw, s.stop, s.leave, s.pass { |x| x + 0.5 }, s.pick(true) { |x| x.to_s }, s.pick(false) { 1 }
  p s.nested, s.keyed
end

# an override that is removed again
def gone = yield(5)
class Gone
  def go = gone { |x| [x] }
end
class GoneSub < Gone
  def gone = yield(1)
  remove_method :gone
end
p Gone.new.go, GoneSub.new.go
