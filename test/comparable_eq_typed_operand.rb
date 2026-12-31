# spinel: share
# Comparable's == hands a <=> whose operand a signature types what a direct
# call hands it, also where the <=> of a class below asks == again: nil, and an
# operand of a type the dispatch table of the <=> methods has no arm for.
class Sized
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  #: (Symbol) -> Integer
  def <=>(o) = n <=> o.to_s.size
end

class SizedAsks < Sized
  def <=>(o) = self == o ? 0 : 1
end

s = Sized.new(2)
p s == :ab, s != :ab, s === :ab, s == :abc
p SizedAsks.new(2) == :ab

class Version
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  #: (Version?) -> Integer
  def <=>(o) = o.nil? ? n <=> 0 : n <=> o.n
end

class VersionAsks < Version
  def <=>(o) = self == o ? 0 : 1
end

v = Version.new(0)
p v == nil, v != nil, v === nil, Version.new(1) == nil, v == Version.new(0)
p VersionAsks.new(0) == nil

class Strict
  include Comparable
  attr_reader :n, :tags
  def initialize(n, tags) = (@n = n; @tags = tags)
  def same_tags?(o) = tags == o.tags
  #: (Strict) -> Integer
  def <=>(o) = same_tags?(o) ? n <=> o.n : 1
end

a = Strict.new(1, [Strict.new(2, [])])
p a == Strict.new(1, [Strict.new(2, [])])
begin
  p a == nil
rescue NoMethodError => e
  puts e.class
end
