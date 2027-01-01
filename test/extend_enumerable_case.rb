# A case on a class that extends Enumerable, named where the case is written.
class Three
  extend Enumerable
  def self.each = yield(3)
end
class Late
  def self.each = yield(1)
end
Late.extend(Enumerable)
class Plain; end

case Three
when Enumerable then puts "a walk"
else puts "none"
end
case Late
in Enumerable then puts "a walk"
else puts "none"
end
case Plain
when Enumerable then puts "a walk"
else puts "none"
end
