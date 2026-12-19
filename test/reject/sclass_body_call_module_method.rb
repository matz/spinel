# A method the program gives Module, called with no receiver in a
# `class << self` body: its self is the singleton class. Refused.
class Module
  def mod_macro(n) = puts("mod_macro #{n} #{self.inspect}")
end
class K
  class << self
    mod_macro :a
  end
end
