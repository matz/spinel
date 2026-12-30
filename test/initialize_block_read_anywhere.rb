# The block given to `new` reaches an initialize that reads its &block parameter only as an argument, in a when arm, in
# an ensure clause, in an operator write or in a pattern
module Runs
  def run(f, x) = f ? f.call(x) : x
end

class AsArgument
  include Runs
  attr_reader :b
  def initialize(b, &blk)
    @b = run(blk, b)
  end
end
p AsArgument.new("a") { |v| v + "blk" }.b
p AsArgument.new("a").b
upcase = proc { |v| v.upcase }
p AsArgument.new("a", &upcase).b
p AsArgument.new("a", &:capitalize).b

class InWhen
  attr_reader :b
  def initialize(b, &blk)
    case b
    when 1 then @b = blk
    when Symbol then @b = nil
    else @b = 0
    end
  end
end
p InWhen.new(1) { |v| v + 1 }.b.call(4)
p InWhen.new(:a) { |v| v + 1 }.b

class InEnsure
  attr_reader :b
  def initialize(b, &blk)
    @b = b
  ensure
    @b = blk ? blk.call(b) : nil
  end
end
p InEnsure.new(3) { |v| v * 7 }.b
p InEnsure.new(3).b

class InOperatorWrite
  attr_accessor :b
  def initialize(b, &blk)
    @b = b
    self.b += blk ? blk.call(b) : 100
  end
end
p InOperatorWrite.new(3) { |v| v * 7 }.b
p InOperatorWrite.new(3).b

class InList
  include Runs
  attr_reader :b
  def initialize(b, &blk)
    @b = [run(blk, b), { of: run(blk, b) }]
  end
end
class InListToo < InList
  def initialize(b, &blk) = super(b * 2, &blk)
end
p InList.new(5) { |v| -v }.b, InListToo.new(5) { |v| -v }.b
klass = [InList, InListToo].last
p klass.new(6) { |v| -v }.b
