# A class that hands itself on from its `class << self` is still built by a
# `new` on what it handed.
class Base
  attr_reader :n
  def initialize(n) = @n = n
end

class Named < Base
  class << self
    def me = self
    def held = { it: self }
    def each_self = yield(self)
    alias again me
  end
end

class Kept < Base
  Y = [self]
  class << self
    def kept = Y
    def later = proc { self }
  end
end

class Opened < Base
end
class << Opened
  def me = self
end

p Named.new(1).n + 1
p Named.me.new("a").n, Named.held[:it].new(:b).n, Named.again.new(2.5).n
Named.each_self { |k| p k.new([1]).n }
p Kept.kept[0].new("c").n, Kept.later.call.new(nil).n
p Opened.me.new("d").n, Opened.new(4).n
