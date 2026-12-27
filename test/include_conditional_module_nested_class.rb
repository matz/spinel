# A class or module written in a module under an `if`, read by its name
# through an include of that module, beside namesakes in another module.
if ARGV.size < 100
  module H
    Z = 2
    class Leaf
      def self.v = :h
      def hi = :hi
    end
    module Tool
      def self.w = :w
      N = 5
    end
    class Leaf
      def yo = :yo
    end
  end
end
module O
  class Leaf; end
  module Tool; end
end
class R
  include H
  def a = Leaf.v
  def b = Leaf.new.hi
  def c = Tool.w
  def d = Tool::N
  def e = Leaf.new.yo
  def f = Class.new(Leaf).new.hi
  def g = Leaf
end
r = R.new
p r.a, r.b, r.c, r.d, r.e, r.f, r.g
class S < R
  def h = Leaf.new.hi
end
p S.new.h
p R::Leaf

if ARGV.size < 100 then module Shared
  class Page
    def self.v = :shared
  end
end else [] end
module Other
  class Page
  end
end
Object.include(Shared)
p Page.v
class PageReader
  def r = Page.v
  def self.s = Page
  p Page.v
end
p PageReader.new.r, PageReader.s
