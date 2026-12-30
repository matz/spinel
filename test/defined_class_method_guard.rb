# A gem requires its extension and asks for one of its methods with defined?,
# to define its own method over it. The branch is known to run, so a question
# about a method whose name is known at run time only is answered.
require_relative "defined_class_method_guard_lib/native"

module Scan
  class << self
    def slow(x) = [x, :slow]

    if defined?(Native.scan)
      def fast(x) = Native.scan(x)
      alias_method :call, :fast
    else
      alias_method :call, :slow
    end
  end

  GONE = defined?(Native.gone) ? :there : :gone
  HIDDEN = defined?(Native.hidden) ? :there : :hidden
  LATER = defined?(Late.scan) ? :there : :later
  LATE = if defined?(Early.scan) then :there else :late end

  module Late
    def self.scan(x) = x
  end
  module Early
    LATE = defined?(Early.scan) ? :there : :late
    def self.scan(x) = x
    NOW = defined?(Early.scan) ? :there : :late
  end
end

p Scan.call(1), Scan.fast(2), Scan.slow(3)
p Scan::GONE, Scan::HIDDEN, Scan::LATER, Scan::LATE, Scan::Early::LATE, Scan::Early::NOW

def asks?(object, name) = object.respond_to?(name)
names = %w[fast call slow scan none]
p names.map { |n| asks?(Scan, n) }, names.map { |n| asks?(Scan::Native, n) }, asks?(5, "abs")
