# An include or prepend in a block that a class method of the class runs
# is a mixin of the class once the block has run
module Greet
  def greet = :greet
  def self.included(base) = puts("included in #{base}")
end

module Loud
  def name = "#{super}!"
  def self.prepended(base) = puts("prepended to #{base}")
end

class Yielded
  def self.run = yield
  run { include Greet }
end
p Yielded.new.greet
p Yielded.include?(Greet)

class Called
  def self.run(&blk) = blk.call
  self.run { include Greet }
end
p Called.new.greet
p Called.ancestors.include?(Greet)

class Base
  def self.setup = yield
end
class Child < Base
  setup { include Greet }
end
p Child.new.greet
p Base.include?(Greet)

class Named
  def self.run = yield
  def name = "named"
  run { prepend Loud }
end
p Named.new.name
p Named.ancestors.first(2)

# the block runs when the method yields to it
class Skipped
  def self.run(flag) = (yield if flag)
  run(false) { include Greet }
end
p((Skipped.new.greet rescue :none))
p Skipped.include?(Greet)

class Taken
  def self.run(flag) = (yield if flag)
  run(true) { include Greet }
end
p Taken.new.greet

# an object made before the block runs
class Early
  def self.run = yield
  first = new
  p((first.greet rescue :none))
  run { include Greet }
  p first.greet
end

# a method of the top level, and one from an extended module
def toplevel_run = yield
class ByTop
  toplevel_run { include Greet }
end
p ByTop.new.greet

module Runner
  def run = yield
end
class ByModule
  extend Runner
  run { include Greet }
end
p ByModule.new.greet

# a module body, mixed into a class
module Bundle
  def self.run = yield
  run { include Greet }
end
class WithBundle
  include Bundle
end
p WithBundle.new.greet
p Bundle.include?(Greet)

# a method that drops its block
class Dropped
  def self.run = nil
  run { include Greet }
end
p((Dropped.new.greet rescue :none))

# a method that raises before it yields, in a rescued begin
class Raised
  def self.run = (raise "no"; yield)
  begin
    run { include Greet }
  rescue => e
    p e.message
  end
end
p((Raised.new.greet rescue :none))

class Rescued
  def self.run = yield
  begin
    run { include Greet }
  rescue => e
    p e.message
  end
end
p Rescued.new.greet

# a block in a block, and another class's method
class Nested
  def self.run = yield
  run { run { include Greet } }
end
p Nested.new.greet

class Helper
  def self.run = yield
end
class ByHelper
  Helper.run { include Greet }
end
p ByHelper.new.greet
p Helper.include?(Greet)

# a method of the same name in another class that stores its block
class Keeper
  def self.run(&blk) = @blk = blk
end
class BesideKeeper
  def self.run = yield
  begin
    run { include Greet }
  rescue => e
    p e.message
  end
end
p BesideKeeper.new.greet
