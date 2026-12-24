module P
  def self.check(v) = [:c, v]
end
P.check(0)
opts = {l: P.method(:check)}
p opts[:l].receiver
