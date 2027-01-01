# A call on `self.class`, or `obj.class`, runs on what the program's own `class` answers
class Other
  def self.tag = :other
  def self.pair(a, b = 2) = [:other, a, b]
  def self.opts(**o) = [:other, o]
  def self.[](*l) = [:other, l]
  def self.each_one = yield(:other)
end

class Plain
  def self.tag = :plain
  def self.pair(a, b = 2) = [:plain, a, b]
  def self.opts(**o) = [:plain, o]
  def self.[](*l) = [:plain, l]
  def self.each_one = yield(:plain)
  def tag = self.class.tag
  def pair = self.class.pair(1)
  def opts = self.class.opts(x: 1)
  def list = self.class[1, 2]
  def keys = self.class[x: 1]
  def blk = self.class.each_one { |v| v }
end

class ByDef < Plain
  def class = Other
end
class ByDefine < Plain
  define_method(:class) { Other }
end
class ByAlias < Plain
  def other = Other
  alias class other
end
module Says
  def class = Other
end
class ByModule < Plain
  include Says
end

[Plain.new, ByDef.new, ByDefine.new, ByAlias.new, ByModule.new].each do |o|
  p o.tag, o.pair, o.opts, o.list, o.keys, o.blk
end
p ByDef.new.class.tag, ByDef.new.class.opts(y: 2), Plain.new.class.tag

# one whose class is not the one it is written in, nor below it
class Alone
  def self.opts(**o) = [:alone, o]
  def class = Other
  def opts = self.class.opts(x: 1)
end
p Alone.new.opts

# ...and an accessor of the class's own, with no class below it
class MarkTarget
  class << self; attr_accessor :mark; end
  self.mark = 1
end
class Marked
  class << self; attr_accessor :mark; end
  self.mark = 2
  def class = MarkTarget
  def read = self.class.mark
  def write(v) = self.class.mark = v
end
m = Marked.new
p m.read, m.class.mark
m.write(5)
p MarkTarget.mark, Marked.mark
m.class.mark = 6
p MarkTarget.mark, Marked.mark
