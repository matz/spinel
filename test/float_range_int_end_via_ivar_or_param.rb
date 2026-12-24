q = 0.5..3
p q.end
class R
  def initialize; @r = 0.5..3; end
  def e; @r.end; end
end
p R.new.e
def e2(x); x.end; end
p e2(0.5..3)
