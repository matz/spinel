# spinel: share
# A class below a core class that gets, removes or undefines its `==` later: a
# call made before that is answered by the core class's `==`, not by one the
# program gives every object, whatever the operand. An object of a class that has
# only Object's `==` and undefines it later is answered by that until then.

def tell(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{name}: #{e.message}"
end
def boxed(v) = [v, 5][0]

class Object
  def ==(o) = o.equal?(3)
end
class List < Array; end
class Gone < Array; end
class Row < Struct.new(:v); end
class Spot < Data.define(:v); end
class Oops < StandardError; end
class Fault < StandardError; end
class Alone; end

def compared(time)
  tell("List #{time}") { [List.new([1]) == 3, List.new([1]) == List.new([1]), List.new([1]) != 3, [List.new([1])].include?(3)] }
  tell("Gone #{time}") { [Gone.new([1]) == 3, boxed(Gone.new([1])) == 3, Gone.new([1]) != 3, Gone.new([1]) == [1]] }
  tell("Fault #{time}") { [boxed(Fault.new("a")) == 3, boxed(Fault.new("a")) != 3, [Fault.new("a")].include?(3)] }
  tell("Alone #{time}") { [boxed(Alone.new) == 3, boxed(Alone.new) == 5, [Alone.new].include?(3)] }
end
compared("first")
tell("Row first") { [Row.new(1) == 3, Row.new(1) == Row.new(1), Row.new(1) != 3] }
tell("Spot first") { [Spot.new(v: 1) == [[1]], Spot.new(v: 1) == { a: [1] }, Spot.new(v: 1) === [nil, 1]] }
tell("Oops first") { [Oops.new("a") == [[1]], Oops.new("a") == { a: [1] }, Oops.new("a") === [nil, 1]] }
tell("List and others") { [List.new([1]) == [1], List.new([1]) == ["a"], List.new([1]) == [1, nil]] }

class List
  def ==(o) = o.equal?(5)
end
class Spot
  def ==(o) = o.equal?(5)
end
class Oops
  def ==(o) = o.equal?(5)
end
class Gone
  def ==(o) = o.equal?(5)
  remove_method :==
end
class Row
  undef_method :==
end
class Fault
  undef_method :==
end
class Alone
  undef_method :==
end
compared("later")
tell("Row later") { boxed(Row.new(1)) == 3 }
tell("Spot later") { [Spot.new(v: 1) == 5, Spot.new(v: 1) == [[1]]] }
tell("Oops later") { [Oops.new("a") == 5, Oops.new("a") == [[1]]] }
