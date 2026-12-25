# A mixin hook whose super is in parentheses or the value of a global's
# write, and a Concern-style pair of hooks whose receiver and condition are
# parentheses with a statement ahead of the local they read.
module Counted
  def self.append_features(base)
    $u = (super)
    base.class_eval("def counted = :yes"); nil
  end
end
class C0; include Counted; end
p C0.new.counted, $u

module Paren
  def self.append_features(base)
    (super)
    base.class_eval("def paren = :paren")
  end
end
class C1; include Paren; end
p C1.new.paren, C1.include?(Paren)

module Concern
  def append_features(base) = ("a".dup; base).class_eval(&@blk)
  def included(base = nil, &block)
    @blk = block if ("a".dup; base).nil?
  end
end
module A
  extend Concern
  included { def x = :x }
end
class U
  include A
end
p U.new.x

module Concern2
  def append_features(base)
    base.class_eval(&@kept)
  end
  def included(base = nil, &block)
    $seen = ($seen || 0) + 1
    @kept = block if base.nil?
  end
end
module B
  extend Concern2
  included { def y = :y }
end
class V
  include B
end
p V.new.y, $seen
