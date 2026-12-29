# An object made before its class got the initialize that sets an ivar never had it set: the ivar is nil there,
# also where its type has no nil of its own (a boolean, a Rational, a Complex, a Class).
class Reopened
  def initialize; end
  def flag = @flag
  def rate = @rate
  def turn = @turn
  def kind = @kind
end
early = Reopened.new
class Reopened
  def initialize
    @flag = true
    @rate = 3r
    @turn = 2i
    @kind = String
  end
end
[early, Reopened.new].each do |o|
  p [o.flag, o.rate, o.turn, o.kind], [o.flag.nil?, o.rate.nil?, o.turn.nil?, o.kind.nil?]
end

# ...and one made with the initialize it inherits, before its class has its own
class Base
  def initialize = @base = 1
  def flag = @flag
  def rate = @rate
  def count = @count
end
class Below < Base
end
inherited = Below.new
class Below
  def initialize
    super
    @flag = true
    @rate = 3r
    @count = 4
  end
end
[inherited, Below.new].each do |o|
  p [o.flag, o.rate, o.count], o.instance_variables
end

# each initialize sets it: no nil
class Always
  def initialize = @on = true
  def on = @on
end
first = Always.new
class Always
  def initialize
    @more = 1
    @on = false
  end
end
p first.on, Always.new.on
