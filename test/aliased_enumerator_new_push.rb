class Enumerator
  def self.factory
    a = []
    yield a
    a
  end
  class << self
    alias new factory
  end
end

xs = [1]
p Enumerator.new { |y| y.<<(*xs) }
p Enumerator.new { |y| cb = -> { y.<<(*xs) }; cb.call }

module Maker
  def build
    xs = [2]
    Enumerator.new { |y| y.<<(*xs, &(p :arg; nil)) }
  end
end
class Builder
  include Maker
end
p Builder.new.build
