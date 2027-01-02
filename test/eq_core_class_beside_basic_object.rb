# spinel: share
# A call made before a class below a core class gets its `==` is answered by the
# core class's, also in a program that gives BasicObject one.

def tell(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{name}: #{e.message}"
end

class List < Array; end
class Row < Struct.new(:v); end
class Oops < StandardError; end

tell("List first") { [List.new([1]) == 3, List.new([1]) == List.new([1]), List.new([1]) != 3] }
tell("Row first") { [Row.new(1) == 3, Row.new(1) == Row.new(1), Row.new(1) != 3] }
tell("Oops first") { [Oops.new("a") == 3, Oops.new("a") == Oops.new("a"), Oops.new("a") != 3] }

class List
  def ==(o) = o == 5
end
class Row
  def ==(o) = o == 5
end
class Oops
  def ==(o) = o == 5
end
class BasicObject
  def ==(o) = o == 3
end
tell("List later") { [List.new([1]) == 3, List.new([1]) == 5, List.new([1]) != 3] }
tell("Row later") { [Row.new(1) == 3, Row.new(1) == 5, Row.new(1) != 3] }
tell("Oops later") { [Oops.new("a") == 3, Oops.new("a") == 5, Oops.new("a") != 3] }
