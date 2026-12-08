# A subclass's `self.new` that calls super into `alias_method :new, :at`
# of its parent, where only the subclass is called: the subclass gets a
# copy of `at` for its own `Epoch.at`, and Era's `at`, which the super
# runs, is kept as well

class Era
  def initialize(n) = @n = n
  attr_reader :n

  class << self
    def at(n)
      o = allocate
      o.send(:initialize, n)
      o
    end
    alias_method :new, :at
  end
end

class Epoch < Era
  def self.new(*args) = super
end

p [Epoch.new(1).class, Epoch.new(1).n]
p [Epoch.at(2).class, Epoch.at(2).n]
