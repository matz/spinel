# Array#join asks a class or a module for its own to_str, as it asks an object
class Both
  def self.to_s = "to_s"
  def self.to_str = "to_str"
end
class Only
  def self.to_str = "only"
end
class Child < Only; end
module Mod
  def self.to_str = "mod"
end
class Nil
  def self.to_s = "nil_to_s"
  def self.to_str = nil
end
class Bad
  def self.to_str = 1
end
class Count
  def self.to_str
    puts "asked"
    "count"
  end
end
class Plain; end
class Obj
  def to_str = "obj"
end

puts ["a", Both].join
puts [Both].join
puts [Only, 1, Child, Mod, Plain, Obj.new, String].join("-")
puts ["a", ["b", Both]].join("-")
puts ["a", Both] * ","
puts ["a", Nil].join("-")
# the first element that is no String is asked twice, as CRuby does
puts ["a", Count, Count].join("-")
puts ["a", 1, Count].join("-")
begin
  ["a", Bad].join
rescue TypeError => e
  puts e.message
end
# a to_str that empties the array leaves nothing to join (17: a full buffer)
DRAINED = []
class Drain
  def self.to_str
    DRAINED.shift while DRAINED.size > 0
    "drain"
  end
end
DRAINED << Drain
16.times { |i| DRAINED << (i.even? ? "x" : :s) }
p DRAINED.join("-"), DRAINED.size
