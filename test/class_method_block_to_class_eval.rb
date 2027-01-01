# A block of definitions given to a class method that hands it to class_eval:
# the methods are those of the class the call runs on, from where it runs.
class Base
  def self.helpers(&block)
    class_eval(&block) if block
    self
  end
end

class App < Base
  helpers do
    def shout(s) = s.upcase
  end

  def run = shout("modular")
end

puts App.new.run
p Base.helpers.equal?(Base), Base.new.respond_to?(:shout)
p App.instance_methods(false).sort, App.singleton_methods.sort, Base.singleton_methods

# each call defines where it stands
class Again < Base
  def shout(s) = "body " + s
  helpers { def shout(s) = "first " + s }
  p new.shout("a")
  helpers { def shout(s) = "second " + s }
  p new.shout("a")
  def shout(s) = "last " + s
  p new.shout("a")
end

# another class as the receiver, and self spelled
class Other < Base
  App.helpers do
    def from_other = 2
  end
  self.helpers do
    def from_other = 3
  end
end
App.helpers do
  def from_top = 4
end
p App.new.from_other, App.new.from_top, Other.new.from_other, Other.new.respond_to?(:from_top)

# a method that does more, and blocks that do
module Sin
  LOG = []
  WHERE = "sin"
  class Base
    def self.helpers(*mods, on: true, &block)
      LOG << [self, mods.size, WHERE]
      r = nil
      if block_given? && on
        r = module_eval(&block)
      end
      LOG << :done
      r
    end
    class << self
      def more(n, &blk)
        return :none unless blk
        class_eval(&blk)
        n + 1
      end
    end
  end
end
class Modular < Sin::Base
  WHERE = "modular "
  R = helpers 1, 2 do
    [1, 2].each { |v| p v }
    @state = 4
    puts WHERE
    def shout(s) = WHERE + s.upcase
    p instance_methods(false)
    def quiet = hidden
    private
    p :between
    def hidden = :h
    p private_instance_methods(false)
    public
    def shown = hidden
    def self.made = [name, @state]
    :last
  end
  p more(4) { def four = 4 }
  helpers(on: false) { def never = 1 }
end
class Two < Sin::Base
  helpers do
    def shout(s) = "two " + s
  end
  p more(1)
end
class Three < Modular
  helpers { def shout(s) = super + "3" }
end
p Modular::R, Modular.made
[Modular.new, Two.new, Three.new].each { |o| puts o.shout("x") }
m = Modular.new
p m.quiet, m.shown, (m.hidden rescue $!.class), m.four, m.respond_to?(:never), Sin::LOG

# a module's method it extends classes with, and a call in a branch
module DSL
  def helpers(&block)
    class_eval(&block) if block
  end
end
class Ext
  extend DSL
  helpers { def pair = 2 }
  if ARGV.size > 3
    helpers { def many = 1 }
  end
end
p Ext.new.pair, Ext.new.respond_to?(:many)

# what the block raises comes out of the call
class Bad < Base
  begin
    helpers do
      def ok = 1
      raise "in block"
    end
  rescue => e
    puts e.message, e.backtrace.first[/in '.*'/]
  end
end
p Bad.new.ok

# names the core has, in the first statement of the class
class Core < Base
  LIMIT = 1
  def z = open(3)
  helpers do
    def open(x) = "o#{x}"
    def then = 7
    private def format(x) = "f#{x}"
    def formatted = format(2)
  end
end
p Core.new.z, Core.new.then, Core.new.formatted, Core.instance_methods(false).sort
