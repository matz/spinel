# singleton_methods lists what a module of CRuby's own, extended by the class, gives it.
require "forwardable"

class Delegating
  extend Forwardable
  def self.own = 1
end
p Delegating.singleton_methods.sort, Delegating.singleton_methods(false)

class Ordered
  p singleton_methods
  extend Comparable
  p singleton_methods.sort
  def self.clamp(a) = a
end
p Ordered.singleton_methods.sort, Ordered.singleton_methods(false)
class Below < Ordered
  def self.own = 1
end
p Below.singleton_methods.sort, Below.singleton_methods(false)

module Brings
  include Comparable
  def brought = 1
end
class Through
  extend Brings
end
p Through.singleton_methods.sort

module Later
end
class Early
  extend Later
end
p Early.singleton_methods.include?(:clamp)
module Later
  include Comparable
end
p Early.singleton_methods.include?(:clamp)

class Late
  def self.own = 1
end
p Late.singleton_methods
Late.extend(Comparable)
p Late.singleton_methods.sort
p [Late, 1][0].singleton_methods.sort

class Walk
  extend Enumerable
  def self.each
    yield 2
    yield 1
  end
end
p Walk.sort, Walk.map { |x| x + 1 }
p Walk.singleton_methods(false), Walk.methods(false), Walk.singleton_class.instance_methods(false)
p Walk.singleton_methods.include?(:each_slice), Walk.singleton_methods.size > 50

# (an alias the class makes of an Enumerable method is the class's own)
class Renamed
  extend Enumerable
  def self.each = yield(1)
  class << self
    alias my_map map
  end
end
p [Renamed, 1][0].map { |x| x + 1 }, Renamed.my_map { |x| x + 2 }
p Renamed.singleton_methods(false).sort, Renamed.singleton_methods.include?(:my_map)

# (behind more includes than one, a module that two of them share)
module M0
  include Comparable
end
module M1
  include M0
end
module M2
  include M1
end
module M3
  include M2
end
module M4
  include M3
end
module M5
  include M4, M3
end
module M6
  include M5
end
module M7
  include M6
end
module M8
  include M7
end
module M9
  include M8
end
module M10
  include M9
end
module M11
  include M10
end
module M12
  include M11
end
module M13
  include M12
end
module M14
  include M13
end
module M15
  include M14
end
module M16
  include M15
end
module M17
  include M16
end
class Deep
  extend M17
  def self.a = 1
end
p Deep.singleton_methods.sort

# (a class or module reopened under a condition that does not hold, and an extend in a block that does not run)
class Plain
  def self.a = 1
end
module Opened; end
if ARGV.length > 0
  class Plain
    extend Forwardable
  end
  module Opened
    include Forwardable
  end
end
class Heir < Plain
  extend Opened
  ARGV.each { extend Forwardable }
end
p Plain.singleton_methods, Heir.singleton_methods
