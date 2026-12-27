# An Array subclass with both missing-method hooks keeps Array#to_ary, by
# whichever name its superclass is written.
module Hooks
  def method_missing(n, *) = n == :to_ary ? [7, 8] : super
  def respond_to_missing?(n, all = false) = n == :to_ary
end
def ask(k)
  k << 1 << 2
  a, b = k
  p k.method(:to_ary).call[0], k.then(&:to_ary)[1], a, b
end

# an alias, of a path, of an alias, of a subclass, and set by name
First = Array
class ByAlias < First
  def method_missing(n, *) = n == :to_ary ? [7, 8] : super
  def respond_to_missing?(n, all = false) = n == :to_ary
end
ask(ByAlias.new)
module Shelf
  Rooted = ::Array
  class List < Array; end
end
class ByPath < Shelf::Rooted
  def method_missing(n, *) = n == :to_ary ? [7, 8] : super
  def respond_to_missing?(n, all = false) = n == :to_ary
end
ask(ByPath.new)
Second = First
class ByChain < Second
  include Hooks
end
ask(ByChain.new)
Third = Shelf::List
class BySubclass < Third
  def method_missing(n, *) = n == :to_ary ? [7, 8] : super
  def respond_to_missing?(n, all = false) = n == :to_ary
end
ask(BySubclass.new)
Object.const_set(:Fourth, Array)
class BySet < Fourth
  def method_missing(n, *) = n == :to_ary ? [7, 8] : super
  def respond_to_missing?(n, all = false) = n == :to_ary
end
ask(BySet.new)

# a name that a later reopening's include lends
module Plain
  class Array; end
end
module Lends
  class Array < ::Array; end
end
class Host
  include Plain
end
class Host
  include Lends
  class Kid < Array
    def method_missing(n, *) = n == :to_ary ? [7, 8] : super
    def respond_to_missing?(n, all = false) = n == :to_ary
  end
end
ask(Host::Kid.new)

# a class that Class.new makes: with the hooks' module, of a subclass, held by
# a local, answered by a method, set by name, and used at once
Made = Class.new(Array) { include Hooks }
ask(Made.new)
class Base < Array; end
OfBase = Class.new(Base) { include Hooks }
ask(OfBase.new)
held = Class.new(Array) { include Hooks }
ask(held.new)
def made = Class.new(Array) { include Hooks }
ask(made.new)
Object.const_set(:SetMade, Class.new(Array) { include Hooks })
ask(SetMade.new)
ask(Class.new(Array) { include Hooks }.new)

# ...and one as a superclass
Sup = Class.new(Array) do
  def extra = 1
end
class UnderMade < Sup
  def method_missing(n, *) = n == :to_ary ? [7, 8] : super
  def respond_to_missing?(n, all = false) = n == :to_ary
end
ask(UnderMade.new)
def answered = Class.new(Array) { def extra = 2 }
Answered = answered
class UnderAnswered < Answered
  def method_missing(n, *) = n == :to_ary ? [7, 8] : super
  def respond_to_missing?(n, all = false) = n == :to_ary
end
ask(UnderAnswered.new)
p UnderMade.new.extra, UnderAnswered.new.extra
OfBegin = begin; Base; end
class UnderBegin < OfBegin
  def method_missing(n, *) = n == :to_ary ? [7, 8] : super
  def respond_to_missing?(n, all = false) = n == :to_ary
end
ask(UnderBegin.new)
OfAnd = true && Class.new(Array) { def extra = 3 }
class UnderAnd < OfAnd
  def method_missing(n, *) = n == :to_ary ? [7, 8] : super
  def respond_to_missing?(n, all = false) = n == :to_ary
end
ask(UnderAnd.new)

# a class that is no Array's still converts
module Inner
  class Array; end
  class Kid < Array
    def method_missing(n, *) = n == :to_ary ? [7, 8] : super
    def respond_to_missing?(n, all = false) = n == :to_ary
  end
end
a, b = Inner::Kid.new
p a, b
