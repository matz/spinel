# A class method a class body calls that defines a method and stores its
# name through a reader the class itself has.
class Command
  @all = {}
  @names = []
  class << self
    attr_reader :all
    attr_accessor :names
    def command(name, help: "")
      all[name] = help
      self.names << name
      define_method("run_#{name}") { |*args| "#{name}(#{args.join(",")})" }
    end
  end
  command :go, help: "moves"
  command :stop
end
p Command.all, Command.names, Command.new.run_go(1, 2), Command.new.run_stop

# the reader of a class above, and of a module the class extends
class Base
  class << self
    attr_reader :list
    def item(name)
      @list ||= []
      list << name
      define_method(name) { name }
    end
  end
end
class One < Base
  item :a
  item :b
end
class Two < Base
  item :c
end
p One.list, Two.list, Base.list, One.new.b, Two.new.c

module Kept
  attr_reader :kept
  def keep(name)
    @kept ||= []
    kept << name
    define_method(name) { self.class.kept.index(name) }
  end
end
class Box
  extend Kept
  keep :x
  keep :y
end
p Box.kept, Box.new.x, Box.new.y
