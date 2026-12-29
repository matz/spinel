# Prepended methods on Enumerator and Random run ahead of builtins on boxed
# receivers, while included ones stay behind, and definition-only prefixes
# remain inert.
class DefOnly
  def helper = 1
end

module ModDefOnly
  class Inner
    def helper = 2
  end
end

module RandP
  def seed = 88
end

class Random
  prepend RandP
  def to_s = "custom_rng"
end

module EnumP
  def size = 99
end

module EnumM
  prepend EnumP
end

module EnumInc
  def peek = 77
end

class Enumerator
  prepend EnumM
  include EnumInc
  define_method(:tag) { :ok }
  alias_method :tag2, :tag
end

e = [[1, 2].each, 2][ARGV.size]
r = [Random.new(1), "s"][ARGV.size]
p [e.size, e.peek, e.tag, e.tag2]
p [r.seed, r.to_s]
