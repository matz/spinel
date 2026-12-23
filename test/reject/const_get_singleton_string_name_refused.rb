# const_get with a String name on the singleton class of a class whose `class << self` sets that constant: the call
# reads the class's own table, which does not hold it, so the program is refused at compile time.
class Holder
  class << self
    SINGLE = 5
  end
end
p Holder.singleton_class.const_get("SINGLE")
