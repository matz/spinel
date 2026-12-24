require "set"
module Enumerable
  def to_set = [is_a?(Range) ? :range : :other, self]
end
p ("a".."c").to_set
