# frozen_string_literal: true
# Precision test for lr_rta: unrelated core calls (Mutex.new, Array#[],
# Set, JSON, BigDecimal, class << self; private) must not over-approximate
# class-value escapes or global CRuby callback unions and force bogus
# versioned-method checks on unrelated user classes.

require "set"
require "json"
require "bigdecimal"

class RtaPrecTarget
  class << self
    private

    def helper_v
      10
    end
  end

  def self.compute(x)
    helper_v + x
  end

  def self.[](x)
    x * 2
  end

  def run(x)
    self.class.compute(x) + RtaPrecTarget[x]
  end
end

# Unrelated core/stdlib activity before reopening RtaPrecTarget:
m = Mutex.new
arr = [10, 20, 30]
x0 = arr[0]
s = Set[1, 2, 3]
j = JSON.generate({ "a" => 1 })
bd = BigDecimal("1.5")

class RtaPrecTarget
  def self.compute(x)
    helper_v + x + 1
  end

  def self.[](x)
    x * 3
  end

  def run(x)
    self.class.compute(x) + RtaPrecTarget[x] + 100
  end
end

t = RtaPrecTarget.new
puts [m.is_a?(Mutex), x0, s.include?(2), j, bd.to_s("F"), t.run(4)].inspect
