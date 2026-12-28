# A comparison in a class body answers true or false: a freeze the program gives FalseClass alone runs there, ahead
# of the class's later defs.
class Object
  def tag = "object"
end
class FalseClass
  def freeze
    puts Late.new.tag
    begin
      p Late.new.v
    rescue NoMethodError
      puts "no v yet"
    end
    self
  end
end
class Late
  X = (1 > 2).freeze
  attr_reader :v
  def tag = "own"
end
puts Late.new.tag
p Late.new.v, Late::X
