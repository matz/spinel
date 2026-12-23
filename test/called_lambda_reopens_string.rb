# A lambda that reopens a builtin class, called at once as a statement:
# the reopening is made as a statement's would be.
-> { class String
  class << self
    alias_method :swapcase, :new
  end
  alias_method :flip, :swapcase
end }.call
p "aB".flip, String.swapcase("z")
proc { class Integer
  def twice = self * 2
end }.call
p 4.twice
module Box
  lambda { class Inner; def v = 7; end }.call
  def self.make = Inner.new.v
end
p Box.make
