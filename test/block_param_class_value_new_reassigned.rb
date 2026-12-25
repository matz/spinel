# A `new` on a block parameter that the block may also set to nil (or to
# another class) constructs the classes the block's call hands it, not
# only those its writes in the block name.
class X
  def m = :x
end
class Y
  def m = :y
end
p [X].map { |k| k = nil if ARGV.size > 99; k.new.m }
p [X, Y].map { |k| k = Y if ARGV.size > 99; k.new.m }
r = []
[Y].each { |k| k = nil if ARGV.size > 99; r << k.new.m }
p r
f = ->(k) { k = nil if ARGV.size > 99; k.new.m }
p f.call(X)
p [X].map { |k| k = nil if ARGV.size == 0; k.nil? ? :none : k.new.m }
begin
  [X].each { |k| k = nil; k.new }
rescue NoMethodError => e
  p e.message
end
