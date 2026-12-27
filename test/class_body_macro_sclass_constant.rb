# A class method written in `class << self`, called by the class body, defines a
# method and names the class itself, or another constant, in its other statements.

class Command
  @all = {}
  class << self
    def all = @all
    def command(name, help)
      Command.all[name] = help
      define_method("run_#{name}") { |*args| "#{name}(#{args.join(",")})" }
    end
  end
  command :go, "moves"
  command :stop, "halts"
end
p Command.all, Command.new.run_go(1, 2), Command.new.run_stop

module Registry
  NAMES = []
end
class Listed
  PREFIX = "x"
  class << self
    def listed(name)
      Registry::NAMES << [PREFIX, name]
      define_method(name) { name }
    end
  end
  listed :a
  listed :b
end
p Registry::NAMES, Listed.new.a, Listed.new.b

# a constant of the module around the class
module Outer
  LOG = []
  class Inner
    class << self
      def logged(name)
        LOG << name
        define_method(name) { name }
      end
    end
    logged :one
    logged :two
  end
end
p Outer::LOG, Outer::Inner.new.one

# a builtin module that the program only calls or reads a constant of
p Math.sqrt(4), Math::PI.floor
