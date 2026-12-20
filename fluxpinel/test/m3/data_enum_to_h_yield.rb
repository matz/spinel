def show(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

class TwoYield < Data.define(:x)
  include Enumerable
  def each = yield(:z, 9)
end
show("two values |a, b|") { TwoYield.new(1).to_h { |a, b| [b, a] } }
show("two values |*a|") { TwoYield.new(1).to_h { |*a| [a.size, a] } }
show("two values |x|") { TwoYield.new(1).to_h { |x| [x.class.name, x] } }

class NoYield < Data.define(:x)
  include Enumerable
  def each = yield
end
show("zero values |x|") { NoYield.new(1).to_h { |x| [x, 1] } }
show("zero values |*a|") { NoYield.new(1).to_h { |*a| [a, 1] } }

class ThreeYield < Data.define(:x)
  include Enumerable
  def each = yield(1, 2, 3)
end
show("three values |*a|") { ThreeYield.new(1).to_h { |*a| a } }

class Pairish
  def to_ary = [:k, 3]
end
class PairYield < Data.define(:x)
  include Enumerable
  def each = yield(Pairish.new)
end
show("to_ary pair") { PairYield.new(1).to_h { |v| v } }

class NilAry
  def to_ary = nil
end
class NilAryYield < Data.define(:x)
  include Enumerable
  def each = yield(NilAry.new)
end
show("to_ary nil") { NilAryYield.new(1).to_h { |v| v } }

class IntAry
  def to_ary = 5
end
class IntAryYield < Data.define(:x)
  include Enumerable
  def each = yield(IntAry.new)
end
show("to_ary Integer") { IntAryYield.new(1).to_h { |v| v } }

class LongAry
  def to_ary = [1, 2, 3]
end
class LongAryYield < Data.define(:x)
  include Enumerable
  def each = yield(LongAry.new)
end
show("to_ary wrong length") { LongAryYield.new(1).to_h { |v| v } }

class IntYield < Data.define(:x)
  include Enumerable
  def each = yield(4)
end
show("no conversion") { IntYield.new(1).to_h { |v| v } }
