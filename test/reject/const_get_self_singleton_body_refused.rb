# const_get on self.singleton_class in a class body whose `class << self` sets that constant: the call reads the
# class's own table, which does not hold it, so the program is refused at compile time.
class Holder
  class << self
    SINGLE = 5
  end
  p self.singleton_class.const_get(:SINGLE)
end
