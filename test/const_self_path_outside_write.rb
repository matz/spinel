# A constant given to a subclass by a path outside its body is the one a
# method of the parent reads through self.
class Codec
  LEVEL = 0
  def self.level = self::LEVEL
  def self.got = const_get(:LEVEL)
  def level = self.class::LEVEL
  def got = self.class.const_get(:LEVEL)
  def self.tag? = defined?(self::TAG)
  def self.tag = self::TAG
end
class Fast < Codec; end
class Slow < Codec; end

Fast::LEVEL = 3
p Codec.level, Fast.level, Slow.level
p Codec.got, Fast.got, Slow.got
p Codec.new.level, Fast.new.level, Slow.new.level
p Fast.new.got, Slow.new.got
p Fast.tag?
Fast::TAG = "f"
p Fast.tag?, Slow.tag?, Fast.tag
begin
  Slow.tag
rescue NameError => e
  puts e.message
end
