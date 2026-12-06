# `true.to_s` is one frozen String CRuby shares. A class-body macro's
# local holding it, read by a residual and by a define_method block, is
# that frozen object, not a fresh copy of its bytes.
class Registry
  def self.cols = (@cols ||= [])
  def self.add(c) = cols << c
end
class Comment
  def self.record(as)
    col = true.to_s
    Registry.add(col)
    define_method(as) { col }
  end
  record :ab
end
c = Registry.cols[0]
p c, c.frozen?, Comment.new.ab.equal?(c), c.equal?(true.to_s)
