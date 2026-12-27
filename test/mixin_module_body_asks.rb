# A module's body asks whether the module has another one, then includes it.
# What extends, prepends or includes the module gets the methods of both.
module Parser
  def parse(s) = [:parse, s]
end

module Deep
  include Parser
end

module Importer
  p include?(Parser), ancestors.size
  include Parser
  p include?(Parser), ancestors.size
  extend Importer
  def read(s) = parse(s)
end

module Nested
  p include?(Parser)
  include Deep
  def read(s) = parse(s)
end

module Lib
  extend Importer
  p read("a")
end

module Other
  extend Nested
end

class Front
  prepend Importer
end

class Plain
  include Nested
end

p Importer.read("b"), Lib.read("c"), Lib.parse("d"), Other.read("e")
p Front.new.read("f"), Front.new.parse("g"), Plain.new.read("h")
p Lib.respond_to?(:parse), Lib.is_a?(Parser), Other.is_a?(Parser)

# a module's hook sees the module's own method, also where a class asks ahead of its include of the module
module Asks
  def self.ask(base) = puts("#{base} #{base.include?(Low)} #{base.method_defined?(:all)}")
  def self.included(base) = ask(base)
end
module Low; end
module High
  include Low
  def all = [:high, (defined?(super) ? super : :top)]
  include Asks
end
class Taker
  p(([new, 1][ARGV.size].all rescue $!.class))
  include High
end
p Taker.new.all

# an extend behind such a call, of a module whose own method covers an included one
module Top
  include High
  def all = [:top, (defined?(super) ? super : :none)]
end
class Extended
  p(([new, 1][ARGV.size].all rescue $!.class))
  extend Top
end
p Extended.all

# an include, behind such a call, of a module that the class has from a prepended module or from its superclass
module Wrap
  prepend Low
end
module Low
  def low = [:low, (defined?(super) ? super : :none)]
end
class Again
  prepend Wrap
  p((new.low rescue $!.class))
  include Low
end
module Base
  def low = [:base, (defined?(super) ? super : :none)]
  prepend Low
end
module Outer
  prepend Base
  def low = [:outer, (defined?(super) ? super : :none)]
end
class Parent
  include Outer
end
class Child < Parent
  p(([new, 1][ARGV.size].low rescue $!.class))
  include Low
end
p Again.new.low, Child.new.low

# ...and from a prepend behind a question
class Asked
  p include?(Asks)
  prepend Wrap
  p((new.low rescue $!.class))
  include Low
end
p Asked.new.low

# an include, behind a question, of a module that brings one the superclass has
module Brings
  include High
end
class Held
  include Top
end
class Kept < Held
  p include?(Asks)
  include Brings
end
p Kept.new.all
class Maybe < Held
  include Brings if ARGV.empty?
end
p Maybe.new.all

# an include behind a conditional one of the same module, and a superclass whose module is opened again further down
module Quiet
  def self.included(base) = base.include?(Quiet)
end
module Who
  def who = [:who, (defined?(super) ? super : :end)]
end
module Whom
  def who = [:whom, (defined?(super) ? super : :end)]
end
class Twice
  include Who if ARGV.size > 3
  include Who, Quiet
end
class Between
  include Who if ARGV.empty?
  include Quiet
  include Who
end
p Twice.new.who, Between.new.who
class Upper
  include Whom, Quiet
  include Who
end
class Lower < Upper
  p include?(Low)
  include Whom
end
p Lower.new.who, Lower.ancestors.first(4)
module Quiet
  def quiet = 1
end
module Whom
  def whom = 1
end

# a superclass that is opened again below its subclass and includes the subclass's module: both have a copy
module Hush
  def self.included(base) = base.include?(Hush)
end
module Whose
  def who = [:whose, (defined?(super) ? super : :end)]
end
class Early
  include Who
end
class Late < Early
  include Whose, Hush
end
class Early
  p include?(Low)
  include Whose
end
p Late.new.who, Early.new.who
