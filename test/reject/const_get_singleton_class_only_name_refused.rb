# const_get on the singleton class of a class for a name the class itself sets (not its singleton): the singleton
# lookup answers the class's constant, which CRuby does not, so the program is refused at compile time.
class Holder
  class << self
    SINGLE = 5
  end
  OTHER = 2
  p self.singleton_class.const_get(:OTHER)
end
