# const_defined? with a literal name on the singleton class of a class whose `class << self` sets that constant:
# the constant lives on the singleton, which this call does not reach yet, so the program is refused at compile time.
class Other
  class << self
    KONST = 9
  end
end
p Other.singleton_class.const_defined?(:KONST)
