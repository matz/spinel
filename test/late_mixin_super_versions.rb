# A class that gets a method by a later include or prepend reaches, before the
# mixin and through its super, the version of the parent's method that is live
# at the call, also where the parent's method is defined again later.
class Plain
  def go(a) = [:one, a]
end
class Kid < Plain; end
class Mate < Plain; end
module Front
  def go(a) = [:front, super]
end
module Back
  def go(a) = [:back, super]
end
module Alone
  def go(a) = [:alone, yield(a)]
end

def pick(i) = [Plain, Kid, Mate][i].new
def show
  p (0..2).map { |i| pick(i).go(1) { |x| x * 10 } }
  p Kid.new.go(2)
end

show
class Kid
  prepend Front
end
show
class Plain
  def go(a) = [:two, block_given? ? yield(a) : a]
end
class Mate
  include Alone
end
show
class Kid
  include Back
end
show

class Base
  def initialize(a) = @v = [:one, a]
  attr_reader :v
end
class Sub < Base; end
class Other
  def initialize(a) = @v = [:other, a]
  attr_reader :v
end
module Init
  def initialize(a) = @v = [:mixin, yield(a)]
end
def make(i) = [Base, Sub, Other][i].new(1) { |x| x * 10 }.v
def made = p((0..2).map { |i| make(i) }, Sub.new(3) { |x| x + 1 }.v)

made
class Sub
  include Init
end
made
class Base
  def initialize(a) = @v = [:two, yield(a)]
end
made
