# A class that has an undef_method of its own answers undef_method, a reopened builtin class too, and removes nothing.
class String
  undef_method :upcase
  def self.undef_method(*a) = puts("us")
  undef_method :downcase
end
p "aB".downcase, ("a".upcase rescue $!.class)
class Array
  class << self
    def undef_method(n) = p([:u, n])
  end
  undef_method "first"
  undef_method :last
end
p [1, 2].first, [1, 2].last
class Tag < String; undef_method :size; end
p Tag.new("abc").size
class String; String.undef_method :swapcase; end
p "a".swapcase
