# A class's own to_enum answers the call in its class methods, a size block and all.
class Own
  class << self
    def to_enum(*a, &b) = [a, b && b.call]
    def each
      return to_enum { 3 } unless block_given?
      yield 1
    end
    def all
      return to_enum(:all) { 4 } unless block_given?
      yield 1
    end
  end
end
p Own.each, Own.all
