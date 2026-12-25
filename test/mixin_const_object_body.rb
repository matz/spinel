module Late; def late = :late; end

# a constant that a body of Object sets again
AGAIN = 3
class Object
  AGAIN = Late
end
p Class.new { include AGAIN }.include?(Late), Module.new { include AGAIN }.include?(Late)
def again_in_method = Class.new { include AGAIN }
p again_in_method.include?(Late)
