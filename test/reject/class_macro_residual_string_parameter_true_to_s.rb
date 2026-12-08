# spinel: reject-define-method-name
# The String parameter is `true.to_s`, a frozen object CRuby shares (the
# block's `<<` raises FrozenError there), not one the call made: it is not
# written afresh, and the macro's define_method is refused.
class Registry
  def self.cols = (@cols ||= [])
  def self.add(c) = cols << c
end
class Comment
  def self.record(col, as)
    Registry.add(col)
    define_method(as) { col << "x"; col }
  end
  record true.to_s, :ab
end
p Comment.new.ab
