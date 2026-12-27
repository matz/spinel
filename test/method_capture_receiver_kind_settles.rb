# A Method of `<<` captured from a block's parameter that the analysis first
# reads as an Array and then settles as the String the yield hands it: the
# Method appends to the String.
class Box
  def v=(x)
  end
end

def with_buf
  buf = +""
  yield buf
end

def run(b)
  with_buf do |s|
    a1 = 1
    s.method(:<<).call("x")
    w = (b.v = a1 + 4)
    s << w.to_s
  end
end
p run(Box.new)
