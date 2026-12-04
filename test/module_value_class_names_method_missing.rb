# A module held in a value of more than one type has no `new`, `allocate`
# or `superclass` (they are Class's): a call of one runs the module's
# singleton method_missing, or raises NoMethodError where it has none, as
# the call on the module's constant does.

module Maker
  def self.method_missing(name, *args) = [:made, name, args]
end
module Plain; end
class Klass; end

def try
  yield
rescue NoMethodError => e
  puts e.message
end

p Maker.new(1)
p [Maker, 1][0].new(1)
p [Maker, 1][0].allocate
p [Maker, 1][0].superclass
def id(v) = v
id(1)
p id(Maker).new(1)
m = Maker
m = 1 if ARGV.size > 99
p m.new(1)
p [Maker, Plain][0].new
try { p [Plain, 1][0].superclass }
try { p [Plain, 1][0].new }
try { p [Plain, 1][0].allocate }
[Plain, Klass].each { |k| try { p k.superclass } }
p [Klass, 1][0].superclass
p [Klass, 1][0].new.class
