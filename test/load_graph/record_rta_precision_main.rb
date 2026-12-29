# frozen_string_literal: true
# Precision fixture for lr_rta (--dump-load-record): unrelated core calls
# (Mutex.new, Array#[]) and `class << self; private` must not escape an
# unreferenced class or fire global CRuby callback unions, so RtaPrecTarget's
# first definitions stay unreached before its reopen (from= at the post-reopen
# call, not at Mutex.new / arr[0]).

class RtaPrecTarget
  class << self
    private

    def helper_v = 10
  end

  def self.compute(x) = helper_v + x
  def self.[](x) = x * 2
  def run(x) = self.class.compute(x) + RtaPrecTarget[x]
end

m = Mutex.new
arr = [10, 20, 30]
x0 = arr[0]

class RtaPrecTarget
  def self.compute(x) = helper_v + x + 1
  def self.[](x) = x * 3
  def run(x) = self.class.compute(x) + RtaPrecTarget[x] + 100
end

puts [m.is_a?(Mutex), x0, RtaPrecTarget.new.run(4)].inspect
