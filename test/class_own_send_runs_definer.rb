# A class's own `send` that defines a method, run by its name or by another
# send: the method it makes is found from then on, and not before.
class Direct
  def self.noop = :noop
  def self.send(*names)
    define_method(:m) { :made }
    names
  end
  def m = :old
end
p Direct.new.m
p Direct.send(:noop)
p Direct.new.m

class Nested
  def self.noop = :noop
  def self.send(*names)
    define_method(:m) { :made }
    names
  end
  def m = :old
end
p Nested.new.m
p Nested.__send__(:send, :noop)
p Nested.new.m

# (on a subclass: the method is the subclass's)
class Above
  def self.noop = :noop
  def self.public_send(*names)
    define_method(:m) { :made }
    names
  end
  def m = :old
end
class Below < Above; end
p Below.new.m, Above.new.m
p Below.__send__(:public_send, :noop)
p Below.new.m, Above.new.m

# (a name no def answers: the class's own send takes it all the same)
class Unknown
  def self.send(*names)
    define_method(:m) { :made }
    names
  end
  def m = :old
end
p Unknown.new.m
p Unknown.__send__(:send, :nothing_of_the_kind)
p Unknown.new.m
