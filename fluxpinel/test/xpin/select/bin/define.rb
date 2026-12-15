# A program with places that spinel refuses: a define_method with a name
# that the program makes when it runs. With `xpin compile --select`, the
# interpreter runs each such define_method, with the self and the locals
# of its place. The interpreter alone has the methods, so the code that
# calls them is in plugins/define.rb.
require_relative "../lib/fields"

module Shop
  SEP = "_"

  module Macros
    SUFFIX = "at"

    # the name has a constant of this module, one of the module around
    # it and a local, and the call is on three lines
    def stamp(name, *more)
      define_method("#{name}#{SEP}#{SUFFIX}") do |by = 1|
        [name, more.size, @base + by, __LINE__, File.basename(__FILE__)]
      end
    end
  end

  class Item
    extend Macros

    def initialize(base) = @base = base
    stamp :made
    stamp :sold, 1, 2

    # one local for two branches: a run reaches one of them
    def grow(kind)
      case kind
      when "double"
        by = 2
        self.class.define_method("#{kind}_it") { @base * by }
      when "triple"
        by = 3
        self.class.define_method("#{kind}_it") { @base * by }
      end
    end
  end
end

class Priced
  UNIT = "base"
end

# a class body in a body of Object: Object is a scope of the place, so
# its constant comes before the one of the superclass
class Object
  UNIT = "yen"

  class Tag < Priced
    def self.unit(name)
      define_method("#{name}_unit") { UNIT }
    end
  end
end

# a builtin class that the program reopens keeps its ancestors in the
# interpreter, and a subclass of it has them
class RuntimeError
end

class Refused < RuntimeError
end

item = Shop::Item.new(10)
item.grow("double")
item.grow("triple")
Tag.unit("made")
NAMES = %w[made sold]
load File.join(__dir__, "../plugins/define.rb")
p Fields.list
