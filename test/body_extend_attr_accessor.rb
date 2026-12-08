# Method-body `extend` of modules declaring attr_reader / attr_writer /
# attr_accessor: methods stay unavailable until the body runs, work when
# combined with non-overlapping body extends, and work through included
# modules.
module AccessorMod
  attr_accessor :x
end

class SingleExt
  def self.activate
    extend AccessorMod
    nil
  end
end

begin
  SingleExt.x
  puts "unexpected"
rescue NoMethodError
  puts "before:NoMethodError"
end
SingleExt.activate
SingleExt.x = 7
p SingleExt.x

module NonOverlapMethod
  def y = 99
end

class PairExt
  def self.a
    extend AccessorMod
    nil
  end

  def self.b
    extend NonOverlapMethod
    nil
  end
end

PairExt.b
PairExt.a
PairExt.x = 12
p [PairExt.x, PairExt.y]

module BaseAttr
  attr_accessor :z
end

module WrapperAttr
  include BaseAttr
end

class TransitiveExt
  def self.arm
    extend WrapperAttr
    nil
  end
end

TransitiveExt.arm
TransitiveExt.z = 55
p TransitiveExt.z
