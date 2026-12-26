# A class that includes Comparable finds Comparable's methods ahead of its
# superclass's: the superclass's own operators come later in the ancestors.
class Base
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = @n <=> o.n
  def <(o) = :base_lt
  def >=(o) = :base_ge
  def ==(o) = :base_eq
  def clamp(a, b) = :base_clamp
  private def between?(a, b) = :base_between
end

class Kid < Base
  include Comparable
end

class Grand < Kid
end

module Wrap
  include Comparable
end

class Via < Base
  include Wrap
end

a = Kid.new(1)
b = Kid.new(2)
p a < b
p a >= b
p a == b
p a != b
p a.clamp(b, b).n
p a.between?(a, b)
p Grand.new(1) < Grand.new(2)
p Via.new(1) < Via.new(2)
p Base.new(1) < Base.new(2)

# the same through a boxed receiver
[a, Grand.new(1), Via.new(1), Base.new(1)].each do |x|
  p [x.class, x < b, x >= b, x == b, x != b, x.clamp(b, b).class]
end

# methods that do come first: the class's own, a module's included after
# Comparable, and a superclass's that includes Comparable itself
module Lt
  def <(o) = :module_lt
end

class Own < Base
  include Comparable
  def <(o) = :own_lt
end

class After < Base
  include Comparable
  include Lt
end

class Before < Base
  include Lt
  include Comparable
end

class Top
  include Comparable
  def <=>(o) = 0
  def <(o) = :top_lt
end

class Again < Top
  include Comparable
end

p Own.new(1) < Own.new(2)
p After.new(1) < After.new(2)
p Before.new(1) < Before.new(2)
p Again.new < Again.new

# a call that runs before the include reaches the superclass's
class Late < Base
end
p Late.new(1) < Late.new(2)
class Late
  include Comparable
end

# a fold by a Symbol known only at run time
%i[< >= ==].each { |op| p [Kid.new(1), Kid.new(2)].inject(op) }

# an object's own method comes ahead of both
one = Via.new(1)
def one.<(o) = :own_object_lt
p one < b

# a subclass's operator, whose answer is no boolean, through a variable of the class
class Odd < Kid
  def <(o) = :odd_lt
end
[Kid.new(1), Odd.new(1)].each { |k| p k < b }

# a method the including class makes private is not Comparable's to answer
class Hidden < Base
  include Comparable
  private :clamp
end
begin
  Hidden.new(1).clamp(b, b)
rescue NoMethodError => e
  puts e.message
end

# nor is an operator the class undefines or closes, to a fold or a boxed receiver
class Shut < Base
  include Comparable
  undef_method :<
  private :>
end
%i[< > <=].each do |op|
  p [Shut.new(1), Shut.new(2)].inject(op)
rescue NoMethodError => e
  puts e.message
end
[Shut.new(1), 1].each do |x|
  p x < 2
rescue NoMethodError => e
  puts e.message
end
two = Shut.new(2)
begin
  [Shut.new(1), two].inject(%i[> <].first)
rescue NoMethodError => e
  p e.args.size, e.args[0].equal?(two)
end

# a word that runs later leaves the calls ahead of it alone
class Closing
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = @n <=> o.n
end
%i[< >].each { |op| p [Closing.new(1), Closing.new(2)].inject(op) }
class Closing
  private :<
  undef_method :>
end

# nor does a word behind a class nested in the body, whose own body calls
class Outer
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = @n <=> o.n
  class Inner
    %i[< >].each { |op| p [Outer.new(1), Outer.new(2)].inject(op) }
  end
  private :<
  undef_method :>
end
