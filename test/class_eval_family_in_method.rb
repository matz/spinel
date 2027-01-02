# A def in a module_eval or module_exec block of a method's body replaces a
# builtin mixin's method when the method runs, as one in class_eval does; and
# a prepended hook may extend the class with Enumerable, as an included one may.
class Ver
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(other) = n <=> other.n
end

def patch_eval
  Ver.module_eval do
    def clamp(low, high) = [:eval, super.n]
  end
end

def patch_exec
  Ver.module_exec do
    def between?(low, high) = [:exec, super]
  end
end

v = Ver.new(5)
low = Ver.new(1)
high = Ver.new(3)
p v.clamp(low, high).n, v.between?(low, high)
patch_eval
p v.clamp(low, high)
patch_exec
p v.between?(low, high)

module Listed
  def self.prepended(base)
    base.extend Enumerable
  end
end

class Store
  def self.each = (yield 3; yield 1)
  prepend Listed
end
p Store.sort, Store.map { |x| x + 1 }, Store.include?(3)
