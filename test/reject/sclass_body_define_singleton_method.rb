# define_singleton_method in a `class << self` body defines a method on
# the singleton class. Refused.
class K
  class << self
    define_singleton_method(:dsm) { 1 }
  end
end
p K.singleton_class.dsm
