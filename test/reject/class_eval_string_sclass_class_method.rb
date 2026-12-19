# A string module_eval in a `class << self` of a class method's body, and a
# string class_eval in the top level's `class << self`: both refused.
class K
  def self.go
    class << self
      module_eval "def solo = 7", __FILE__, __LINE__
    end
    solo
  end
end
class << self
  class_eval "def one = 1"
end
p K.go, one
