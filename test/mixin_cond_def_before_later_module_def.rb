# A module's def under a condition the run decides, in front of another
# included module whose own def comes later: before that def runs, a call
# finds no method where the condition left the first module's def unmade.

module SkipLeft; end
module SkipRight; end
class SkipHost
  include SkipRight
  include SkipLeft
end
unless ARGV.empty?
  module SkipLeft; def chosen = 1; end
end
p((SkipHost.new.chosen rescue $!.class))
module SkipRight; def chosen = 2; end
p((SkipHost.new.chosen rescue $!.class))

module RunLeft; end
module RunRight; end
class RunHost
  include RunRight
  include RunLeft
end
if ARGV.empty?
  module RunLeft; def chosen = 1; end
end
p((RunHost.new.chosen rescue $!.class))
module RunRight; def chosen = 2; end
p((RunHost.new.chosen rescue $!.class))

# with arguments and a block
module ArgLeft; end
module ArgRight; end
class ArgHost
  include ArgRight
  include ArgLeft
end
unless ARGV.empty?
  module ArgLeft; def pick(a, b = 2) = yield(a + b); end
end
p((ArgHost.new.pick(1) { |v| v * 10 } rescue $!.class))
module ArgRight; def pick(a, b = 5) = yield(a * b); end
p ArgHost.new.pick(3) { |v| v + 1 }
p ArgHost.new.pick(3, 4) { |v| v + 1 }

# a middle module's def that calls super into the later one
module ThreeLeft; end
module ThreeMid; end
module ThreeRight; end
class ThreeHost
  include ThreeRight
  include ThreeMid
  include ThreeLeft
end
unless ARGV.empty?
  module ThreeLeft; def chosen = 1; end
end
p((ThreeHost.new.chosen rescue $!.class))
module ThreeMid; def chosen = [:mid, super]; end
p((ThreeHost.new.chosen rescue $!.class))
module ThreeRight; def chosen = 2; end
p ThreeHost.new.chosen

# a bare-word call in the includer's method raises NameError there, a call
# with a receiver NoMethodError; with a method_missing, it runs that
module BareLeft; end
module BareRight; end
class BareHost
  include BareRight
  include BareLeft
  def ask = [(chosen rescue $!.class), (self.chosen rescue $!.class), [1].map { (chosen rescue $!.class) }]
end
unless ARGV.empty?
  module BareLeft; def chosen = 1; end
end
p BareHost.new.ask
module BareRight; def chosen = 2; end
p BareHost.new.ask

module MmLeft; end
module MmRight; end
class MmHost
  include MmRight
  include MmLeft
  def ask = (chosen rescue $!.class)
  def method_missing(name, *args) = [:missing, name]
  def respond_to_missing?(name, include_private = false) = false
end
unless ARGV.empty?
  module MmLeft; def chosen = 1; end
end
p MmHost.new.ask
module MmRight; def chosen = 2; end
p MmHost.new.ask
