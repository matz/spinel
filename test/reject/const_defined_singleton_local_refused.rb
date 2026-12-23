# const_defined? through a local that holds the singleton class of a class whose `class << self` sets that constant:
# the call reads the class's own table, which does not hold it, so the program is refused at compile time.
class Holder
  class << self
    SINGLE = 5
  end
end
sc = Holder.singleton_class
p sc.const_defined?(:SINGLE)
