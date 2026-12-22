# const_get with the own-only flag false on the singleton class of a class whose `class << self` sets that constant:
# the analysis reads the call as the class's own, so the program is refused at compile time.
class Holder
  class << self
    SINGLE = 5
  end
end
p Holder.singleton_class.const_get(:SINGLE, false)
