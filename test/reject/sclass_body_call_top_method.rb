# A method of the program called with no receiver in a `class << self`
# body: CRuby runs it with the singleton class as self. Refused.
def top_helper(x) = puts("top #{x} #{self.inspect}")
class K
  class << self
    top_helper(1)
  end
end
