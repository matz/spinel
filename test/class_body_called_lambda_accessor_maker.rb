# An attr_reader can make the maker. A lambda aliased to it is then the
# program's own, so lambda { private }[] calls the stored proc and the word
# does not apply.
class C
  @proc = -> { :own }
  class << self
    attr_reader :proc
    alias lambda proc
  end
  lambda { private }[]
  def h = 1
end
p C.public_method_defined?(:h)
