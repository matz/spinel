# const_get with a literal name on the singleton class of a class whose `class << self` sets that constant: the
# constant lives on the singleton, which this call does not reach yet, so the program is refused at compile time.
class Holder
  class << self
    SINGLE = 5
  end
end
p Holder.singleton_class.const_get(:SINGLE)
