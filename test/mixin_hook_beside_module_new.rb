# Hooks that ask, on modules made with Module.new, whose own bodies mix modules in.
$log = []
module Tracks
  def self.extended(base) = base.instance_variable_set(:@deps, [])
end
module Low
  def low = :low
end
def deep(base, left = 2) = left > 0 ? deep(base, left - 1) : [base].each { |b| $log << b.include?(Low) }
Asks = Module.new {
  extend Tracks
  def self.included(base) = [base].each { |b| deep(b) }
  module_eval { def asks = :asks }
}
class Holder
  Inner = Module.new {
    extend Tracks
    module_eval { def hi = "hi" }
  }
  __send__(:include, Inner)
  include Asks
  include Low
end
class Below < Holder
  Own = Module.new {
    include Asks
    def own = [asks, low]
  }
  include Own
end
p Holder.new.hi, Holder::Inner, Holder.new.asks, Holder.new.low
p Below.new.own, Below.ancestors.first(3)
p $log

# a module that includes one it makes itself, which extends the module back
module Round
  def self.prepended(base) = (base.class_eval { $log << include?(Low) }; $log << base.include?(Low))
  Back = Module.new {
    extend Round
    def back = :back
  }
  __send__(:include, Back)
  def round = :round
end
class Rounded
  prepend Round
  include Low
end
p Rounded.new.back, Rounded.new.round, Round::Back.round, $log.last(2)
