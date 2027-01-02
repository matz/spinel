# spinel: share
# A class below Struct, Data or an exception that undefines `==` later is
# compared by the core class's until then, though it or its parent gets an `==`
# of its own in between.

def tell(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{name}: #{e.message}"
end
def boxed(v) = [v, 5][0]

class Row < Struct.new(:v); end
class SubRow < Row; end
class OwnRow < Struct.new(:v); end
class Spot < Data.define(:v); end
class SubSpot < Spot; end
class OwnSpot < Data.define(:v); end
class Oops < StandardError; end
class SubOops < Oops; end

def compared(time)
  tell("Row #{time}") { [boxed(Row.new(1)) == 3, boxed(Row.new(1)) == Row.new(1)] }
  tell("SubRow #{time}") { [boxed(SubRow.new(1)) == 3, boxed(SubRow.new(1)) == SubRow.new(1)] }
  tell("SubRow != #{time}") { boxed(SubRow.new(1)) != 3 }
  tell("SubRow in #{time}") { [SubRow.new(1)].include?(3) }
  tell("known SubRow #{time}") { SubRow.new(1) == 3 }
  tell("OwnRow #{time}") { [boxed(OwnRow.new(1)) == 3, boxed(OwnRow.new(1)) == OwnRow.new(1)] }
  tell("known OwnRow #{time}") { OwnRow.new(1) == 3 }
  tell("Spot #{time}") { [boxed(Spot.new(v: 1)) == 3, boxed(Spot.new(v: 1)) == Spot.new(v: 1)] }
  tell("SubSpot #{time}") { [boxed(SubSpot.new(v: 1)) == 3, boxed(SubSpot.new(v: 1)) == SubSpot.new(v: 1)] }
  tell("OwnSpot #{time}") { [boxed(OwnSpot.new(v: 1)) == 3, boxed(OwnSpot.new(v: 1)) == OwnSpot.new(v: 1)] }
  tell("Oops #{time}") { [boxed(Oops.new("a")) == 3, boxed(Oops.new("a")) == Oops.new("a")] }
  tell("SubOops #{time}") { [boxed(SubOops.new("a")) == 3, boxed(SubOops.new("a")) == SubOops.new("a")] }
  tell("SubOops != #{time}") { boxed(SubOops.new("a")) != 3 }
  tell("SubOops in #{time}") { [SubOops.new("a")].include?(3) }
end
compared("first")

class Row
  def ==(o) = o == 3
end
class OwnRow
  def ==(o) = o == 3
end
class Spot
  def ==(o) = o == 3
end
class OwnSpot
  def ==(o) = o == 3
end
class Oops
  def ==(o) = o == 3
end
compared("then")

class SubRow
  undef_method :==
end
class OwnRow
  undef_method :==
end
class SubSpot
  undef_method :==
end
class OwnSpot
  undef_method :==
end
class SubOops
  undef_method :==
end
compared("later")
