# A class macro called by an alias of its name defines its methods as by the name itself.
module Options
  def opt(name, value = 5, k: 0)
    define_method(name) { [name, value, k] }
  end
  alias option opt
end

class Extended
  extend Options
  option :a, 1, k: 2
  option :b
end

class AliasedHere
  extend Options
  class << self
    alias_method :setting, :opt
  end
  setting :a
end

class Base
  class << self
    def flag(name)
      (@flags ||= []) << name
      define_method(name) { name }
    end
    alias switch flag
    alias toggle switch
    attr_reader :flags
  end
  switch :base
  toggle :chained
end

class Sub < Base
  def self.flag(name) = define_method(name) { [:sub, name] }
  switch :old
  flag :new
end

# redefined to call what it was
class Wrapped
  class << self
    def pair(name) = define_method(name) { name }
    alias plain_pair pair
    def pair(name)
      plain_pair(name)
      plain_pair(:"#{name}?")
    end
  end
  pair :a
end

p Extended.new.a, Extended.new.b, AliasedHere.new.a
p Base.flags, Base.new.base, Base.new.chained
p Sub.flags, Sub.new.old, Sub.new.new
p Wrapped.new.a, Wrapped.new.a?
