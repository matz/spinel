# A mixin between a hook's def and its redefinition under a condition runs the
# hook that stands there, through the dispatcher the conditional def becomes.
module Same
  def self.included(b) = puts("v1 #{b}")
end
class SameA; include Same; end
module Same
  def self.included(b) = puts("v2 #{b}") if ARGV.size < 100
  class Inner; include Same; end
end
module Two
  def self.included(b) = puts("t1 #{b}") if ARGV.size > 100
end
class TwoA; include Two; end
module Two
  def self.included(b) = puts("t2 #{b}") if ARGV.size < 100
end
class TwoB; include Two; end
module Three
  def self.included(b) = puts("h1 #{b}") if ARGV.size < 100
end
class ThreeA; include Three; end
module Three
  def self.included(b) = puts("h2 #{b}") if ARGV.size > 100
end
class ThreeB; include Three; end
module Ext
  def self.extended(b) = puts("e1 #{b}")
end
class ExtA; extend Ext; end
module Ext
  def self.extended(b) = puts("e2 #{b}") if ARGV.size < 100
end
class ExtB; extend Ext; end
module Pre
  def self.prepended(b) = puts("p1 #{b}")
end
class PreA; prepend Pre; end
module Pre
  def self.prepended(b) = puts("p2 #{b}") if ARGV.size < 100
end
class PreB; prepend Pre; end

# The mixin sees the second singleton arm before the dispatcher is installed.
module Staged
  class << self
    def included(b) = puts("first #{b}") if ARGV.size > 100
    def included(b) = puts("second #{b}") if ARGV.size < 100
  end
end
class Middle; include Staged; end
module Staged
  class << self
    def included(b) = puts("last #{b}") if ARGV.size < 100
  end
end
