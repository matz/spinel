# A method added to Numeric that yields (or takes &b) and calls itself takes
# the block of a call on an Integer or a Float.
class Numeric
  def ty
    ty if ARGV.size > 99
    yield
  end
  def tz
    self.tz { 2 } if ARGV.size > 99
    block_given? ? yield(self) : 0
  end
  def tb(&b)
    tb if ARGV.size > 99
    b ? b.call(self) : 0
  end
  def plain(x) = x + 1
end
p 4.ty { 1 }
p 4.tz { |s| s * 2 }, 4.tz
p 4.tb { |s| s + 1 }, 4.tb
p 4.5.ty { :f }
p 4.5.tz { |s| s * 2 }
p 3.plain(1)
