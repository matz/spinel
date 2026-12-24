class Base
  def self.dflt(k = self) = k
  def self.nm(n = name) = n
end
class Kid3 < Base; end
m = Kid3.method(:dflt)
p m.call
p Kid3.dflt
p Kid3.method(:nm).call
p Kid3.method(:dflt).to_proc.call
p [Kid3, Base].map { |k| k.method(:dflt).call }
p Kid3.public_send(:dflt), Kid3.send(:nm)
