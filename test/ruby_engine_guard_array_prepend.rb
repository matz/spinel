# A RUBY_ENGINE guard is folded beside Array#prepend and String#prepend on
# an ivar or a local (Active Support's inflections.rb writes
# `@plurals.prepend([rule, replacement])`): a prepend of Array or String
# literals is Array#prepend or String#prepend, which leave String#== as it is
class String
  def camelize = capitalize
  alias_method :camelcase, :camelize
end

class Rules
  def initialize
    @plurals = []
  end

  def plural(rule, replacement)
    @plurals.prepend([rule, replacement])
  end

  attr_reader :plurals
end

class Object
  if RUBY_ENGINE == "spinel"
    def probe(name, &block)
      raise NotImplementedError, "probe #{name}"
    end
  else
    def probe(name, &block)
      singleton_class.send(:define_method, name) { |*a| super(*a) }
      block.call(self)
    end
  end
end

r = Rules.new
r.plural("a", "b")
r.plural("c", "d")
s = +"y"
s.prepend("x")
m = ARGV.empty? ? :respond_to? : :probe
p r.plurals, s, "ab".camelcase, Object.new.send(m, :x)
