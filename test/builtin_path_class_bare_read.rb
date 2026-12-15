# A class written under a builtin through a compact header (`class
# Integer::Unit`) is the builtin's constant: a bare read of its leaf from
# the top level, or from a module that has no such constant, names nothing.
# The read raises NameError and defined? answers nil, as in CRuby; the
# compiler used to find the class by its leaf.

class Integer::Unit
  def w = :unit
end
class String::Helper
  def w = :string_helper
end
module M
  class Helper
    def w = :m_helper
  end
  def self.own = Helper.new.w
end

p defined?(Unit), defined?(Helper), defined?(Integer::Unit), defined?(M::Helper)
p(begin; Unit.new.w; rescue NameError => e; e.message; end)
p(begin; Helper.new.w; rescue NameError => e; e.message; end)
p Integer::Unit.new.w, String::Helper.new.w, M.own
p Integer.const_defined?(:Unit), Object.const_defined?(:Unit)
p Integer::Unit.name, String::Helper.name

# a reopening of the builtin has the class in its lexical scope
class Integer
  def unit = Unit.new.w
end
class Symbol
  def unit = (Unit.new.w rescue :none)
end
p 3.unit, :a.unit
