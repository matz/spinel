# super from a hash of the program reaches Object#hash
def t; p yield; rescue Exception => e; puts "#{e.class}: #{e.message}"; end

class Plain; def hash = super; def eql?(o) = super; end
class Below < Plain; def hash = super; end
module ById
  attr_writer :id
  def hash = @id ? [self.class, @id].hash : super
  def eql?(o) = super || (o.instance_of?(self.class) && !@id.nil? && hash == o.hash)
end
class Record; include ById; end
class Err < StandardError; def hash = super; end
[Plain, Below, Record, Err].each do |k|
  a, b = k.new, k.new
  t { [k, a.hash == a.hash, a.hash == b.hash, a.hash.class] }
  t { [{ a => 1 }[a], { a => 1 }[b], [a, a, b].uniq.size] }
  t { a.hash == Kernel.instance_method(:hash).bind_call(a) } unless k == Err
end
t { Plain.new.hash == Object.new.hash }
t { a, b = Record.new, Record.new; a.id = b.id = 5; [a.hash == b.hash, { a => 1 }[b], [a, b].uniq.size] }
t { o = Object.new; h = o.hash; def o.hash = super; [o.hash == h, { o => 1 }[o]] }
t { o = Object.new; h = o.hash; def o.hash = super + 1; o.hash == h + 1 }
class Args; def hash(x) = super; end
t { Args.new.hash(1) }
class Klass; def self.hash = super; end
t { Klass.hash == Klass.hash }
Point = Struct.new(:x) { def hash = super }
t { [Point.new(1).hash == Point.new(1).hash, { Point.new(1) => 2 }[Point.new(1)]] }
class Bare < BasicObject; def hash = super; end
t { Bare.new.hash }
module Mixed; def hash = super; end
class Before; prepend Mixed; end
t { Before.new.hash == Before.new.hash }
class Kerneled < BasicObject; include ::Kernel; def hash = super; end
t { k = Kerneled.new; k.hash == k.hash }
o = Object.new
o.extend(Mixed)
t { o.hash.class }
class Object; def hash = super; end
t { Object.new.hash.class }
# from here on: a hash of the program in Kernel has nothing above it
module Kernel; def hash = super; end
t { Object.new.hash }
class Object; remove_method :hash; end
t { Object.new.hash }
t { Plain.new.hash }
