# Requiring Singleton (whose self.included hook calls klass.extend) in a
# program with a computed send must not refuse packages/singleton/singleton.rb
# just because:
#   1. another module's self.included hook is called by `include Other`,
#   2. an unrelated module defines `def included; super; end` (like Concern),
#   3. a plain data String or Symbol literal spells "included" / :included.
require "singleton"

module Singleton
  def duplicable?
    false
  end
end

module Other
  def self.included(base)
    @seen = base.name
  end

  def self.seen
    @seen
  end
end

class Host
  include Other
end

module ConcernLike
  def included(base = nil)
    if base.nil?
      :macro
    else
      super
    end
  end
end

module UsingConcern
  extend ConcernLike
end

class Counter
  include Singleton
  attr_accessor :n
  def initialize = @n = 0
end

def call_op(o1, op, o2)
  o1.__send__(op, o2)
end

class Calc
  def add(x) = x + 10
end

msg = "included"
meta = { included: true }
op = ARGV[0] || "add"
Counter.instance.n = 7

p msg, meta[:included]
p Other.seen
p UsingConcern.included
p Counter.instance.n, Counter.instance.duplicable?
p call_op(Calc.new, op, 5)
