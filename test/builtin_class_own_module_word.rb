# A reopened builtin class's own alias_method, define_method, attr_reader and the like take the calls of its body: what
# they do not hand on to Module's by a super declares nothing.
class Array
  def self.alias_method(*a) = p([:alias, a])
  def self.attr_reader(*a) = p([:attr, a])
  def self.define_method(*a) = p([:define, a])
  def self.undef_method(*a) = p([:undef, a])
  def self.remove_method(*a) = p([:remove, a])
  def self.private(*a) = p([:private, a])
  def zz = 1
  alias_method :yy, :zz
  attr_reader :q
  define_method(:w) { 3 }
  undef_method :zz
  remove_method :zz
  private :zz
end
class Array
  attr_reader :later
end
p [].respond_to?(:yy), ([].yy rescue :none), Array.method_defined?(:yy)
p [].respond_to?(:q), [].respond_to?(:w), [].respond_to?(:later), [].zz

class String
  def self.alias_method(a, b)
    p [:alias, a, b]
    super
  end
  def self.define_method(n, &b)
    p [:define, n]
    super
  end
  def shout = upcase + "!"
  alias_method :yell, :shout
  define_method(:twice) { self + self }
end
p "ab".yell, "ab".twice
