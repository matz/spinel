# An Integer shifted by a Float is an Integer: a freeze the program gives Integer runs in the class body, ahead of the
# class's later defs. Run under --int-overflow=promote, where Integer's own method stays in its class.
class Object
  def tag = "object"
end
class Integer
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
  X = (1 << 1.0).freeze
  Y = (8 >> 1.0).freeze
  attr_reader :v
  def tag = "own"
end
puts Late.new.tag
p Late.new.v, Late::X, Late::Y
