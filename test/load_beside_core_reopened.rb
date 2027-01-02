# A load whose path no method of the program's makes, in a program that reopens
# String and File and has methods of the same names elsewhere.
class String
  def shout = upcase + "!"
  def upcase = "other"
end
module Inner
  class File; end
  # (Inner::File's)
  def File.join(*) = "zz"
  class String
    def +(other) = 2
  end
end
class X
  def downcase = "zz"
end
class Symbol
  def to_s = "symbol"
end
BEGIN {
  load File.join(__dir__, "load_beside_core_reopened", "lib ".strip, "zz_first.rb")
}
# (after the load in BEGIN)
class String
  def strip = "zz"
end
if false
  class Integer
    def to_s = "zz"
  end
end
# (the same answer as the builtin's)
def __dir__ = File.dirname(__FILE__)
load File.join(__dir__, "load_beside_core_reopened", "LIB".downcase, ["zz_leaf.rb", :unused].first)
# the path above is made before this runs
class Array
  def first = "zz"
end
X = String unless defined?(X)
p "a".shout, "A".strip, [1].first, X.new.downcase, Inner::File.join
