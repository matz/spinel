# A reopened Enumerable method that calls a builtin-owned method on an
# Array subclass with its own each keeps its own each calls on that
# subclass's each.
class TenEach < Array; def each; super { |x| yield x * 10 }; end; end
module Enumerable
  def count(&b)
    a = TenEach[1, 2]; s = 0
    a.each { |x| s += x }
    a.count { false } if s < 0
    s
  end
end
p (1..2).count { true }
