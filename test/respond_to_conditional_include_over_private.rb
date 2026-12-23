# respond_to? of a name a conditional include's public method gives a
# class over a private method of its parent: true only where the include
# ran.
class A; private def m = 1; end
module Pub; def m = 2; end
class B < A
  include Pub if ARGV.empty?
end
b = B.new
p b.respond_to?(:m)
p B.new.respond_to?(:m)
p b.respond_to?(:m, true)
p b.m

class B2 < A
  include Pub if ARGV.size > 99
  def x = 1
end
p B2.new.respond_to?(:m)
p B2.new.respond_to?(:m, true)
