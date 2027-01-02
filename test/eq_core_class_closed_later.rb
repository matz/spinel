# spinel: share
# A class below a core class that closes its `==` later: until then the core
# class's answers a call, which nothing refuses, and not one the program gives
# every object.

def tell(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{name}: #{e.message}"
end

class Object
  def ==(o) = o.equal?(3)
end
class Word < String; end
class List < Array; end
class Oops < StandardError; end
class LaterOops < Oops; end
class Row < Struct.new(:v); end

tell("Word first") { [Word.new("a") == 3, Word.new("a") == "a", Word.new("a") != 3] }
tell("List first") { [List.new([1]) == 3, List.new([1]) == [1], List.new([1]) != 3] }
tell("LaterOops first") { [LaterOops.new("a") == 3, LaterOops.new("a") == LaterOops.new("a"), LaterOops.new("a") != 3] }
tell("Row first") { [Row.new(1) == 3, Row.new(1) == Row.new(1), Row.new(1) != 3] }

class Word
  private def ==(o) = o.equal?(5)
end
class List
  protected def ==(o) = o.equal?(5)
end
class LaterOops
  private def ==(o) = o.equal?(5)
end
class Row
  private
  def ==(o) = o.equal?(5)
end
tell("Word later") { Word.new("a") == 5 }
tell("List later") { List.new([1]) == 5 }
tell("LaterOops later") { LaterOops.new("a") == 5 }
tell("Row later") { Row.new(1) == 5 }
