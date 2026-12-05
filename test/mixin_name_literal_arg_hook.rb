# Array#prepend and String#prepend given a literal, and Array#prepend on
# an ivar that holds an Array literal given a parameter, called in a block
# before a module is reopened with a second `extend self`: an extended
# hook's class_eval block writes the extending module's own ivar
module Hooks
  def self.extended(base)
    base.class_eval do
      @hooks = []
    end
  end
end

module AS
  extend Hooks
end

class Rules
  attr_reader :plurals, :name, :singulars

  def initialize
    @plurals = []
    @name = String.new("s")
    @singulars = []
  end

  def singular(rule)
    @singulars.prepend(rule)
  end

  def plural(rule, replacement)
    @plurals.prepend([rule, replacement])
    @name.prepend("ie")
  end
end

module Infl
  extend self

  def inflections
    yield Rules.new
  end
end

rules = nil
Infl.inflections { |x| x.plural(/s$/, "es"); x.singular("s"); x.singular("ies"); rules = x }

module Infl
  extend self
end

p AS.instance_variable_get(:@hooks)
p rules.plurals
p rules.name
p rules.singulars
p Infl.respond_to?(:inflections)
