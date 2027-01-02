# spinel: share
# A compare on a receiver of a known class raises once the class has undefined
# its `==`, as one on a boxed receiver does.

def tell(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{name}: #{e.message}"
end

class Plain
  def ==(o) = true
end
class Row < Struct.new(:v)
  def ==(o) = super || o == 1
end
class Oops < StandardError
  def ==(o) = super || o == 1
end
class List < Array
  def ==(o) = o == 1
end
class Both < Plain; end
plain = Plain.new
row = Row.new(1)
oops = Oops.new("a")
list = List.new([1])
both = Both.new
tell("plain") { [plain == 1, plain == plain, plain != 1] }
tell("row") { [row == 1, row == Row.new(1), row != 1] }
tell("oops") { [oops == 1, oops == Oops.new("a"), oops != 1] }
tell("list") { [list == 1, list == [1], list != 1] }
tell("both") { [both == 1, both == both, both != 1] }

class Plain
  undef ==
end
class Row
  undef ==
end
class Oops
  undef ==
end
class List
  undef ==
end
tell("plain") { plain == 1 }
tell("plain, itself") { plain == plain }
tell("plain !=") { plain != 1 }
tell("row") { row == 1 }
tell("row, equal") { row == Row.new(1) }
tell("oops") { oops == 1 }
tell("oops, itself") { oops == oops }
tell("oops, equal") { oops == Oops.new("a") }
tell("list") { list == 1 }
tell("list, equal") { list == [1] }
tell("both") { both == 1 }
begin
  p plain == 1
rescue NoMethodError => e
  puts e.message
end
puts(begin; plain == 1 ? "yes" : "no"; rescue NoMethodError; "none"; end)

class Again
  def ==(o) = o == 1
end
again = Again.new
p again == 1, again == 2
class Again
  undef ==
end
begin
  p again == 1
rescue NoMethodError => e
  puts e.message
end
class Again
  def ==(o) = o == 2
end
p again == 1, again == 2

# So does one of a class that only undefines it, below a core class, and one on
# self, by send or with a safe navigation.
class Word < String
  undef ==
end
class Keys < Hash
  undef ==
end
class Spot < Data.define(:v)
  undef ==
end
class Fault < StandardError
  undef ==
end
class Bounds < Range
  undef ==
end
class Order
  include Comparable
  def <=>(o) = 0
  undef ==
end
tell("word") { Word.new("a") == "a" }
tell("keys") { Keys.new == {} }
tell("spot") { Spot.new(v: 1) == Spot.new(v: 1) }
tell("fault") { Fault.new("a") == Fault.new("a") }
tell("bounds") { Bounds.new(1, 2) == Bounds.new(1, 2) }
tell("order") { Order.new == 1 }
class Low < Row
  def eq(o) = self == o
  def eq?(o) = (self == o rescue :gone)
end
low = Low.new(1)
p low.eq?(1)
tell("self") { low.eq(1) }
tell("send") { low.send(:==, 1) }
tell("safe") { low&.==(1) }
