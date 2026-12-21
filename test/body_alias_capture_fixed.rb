class C
  def original = __callee__
  def self.snapshot
    alias_method :copied, :original
    nil
  end
end
C.snapshot
c = C.new
f = c.method(:copied)
g = c.method(:original)
p f.call, g.call, f == g, f.hash == g.hash, {f => :ok}[g]
p C.instance_method(:copied) == C.instance_method(:original)
class C
  def original = :later
end
p f == c.method(:original), f.call, c.original
