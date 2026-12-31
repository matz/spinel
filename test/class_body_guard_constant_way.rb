# A file whose first require is skipped runs at the second one, after a write between the two.
module LateCfg; LATE_ON = true; end
require_relative "class_body_guard_constant_way/via" if ENV["SPINEL_NO_SUCH_ENV_VAR_XYZ"]
LateCfg::LATE_ON &&= false
require_relative "class_body_guard_constant_way/via"
p LoadedLate.new.m, LoadedLate.new.n

# A module on the way to the constant is replaced ahead of the guard.
module Way
  module Inner; WAY_ON = true; end
end
module NoFlag; end
module Way
  Inner = NoFlag
end
begin
  class ThroughWay
    if !!Way::Inner::WAY_ON
      def m = :yes
    end
  end
rescue NameError => e
  puts "way:#{e.class}"
end
begin
  class ThroughObject
    if !!Object::Way::Inner::WAY_ON
      def m = :yes
    end
  end
rescue NameError => e
  puts "object:#{e.class}"
end

# With no such write the guard is decided as before.
module Kept
  module Inner; KEPT_ON = true; end
end
class ThroughKept
  if Kept::Inner::KEPT_ON
    def self.s = 1
  end
end
p ThroughKept.respond_to?(:s)
