# The searches and comparisons of an Array or a Hash ask the == that a class
# or module defines itself; eql? and a Hash key ask for the same class.
class LM < Module
  def initialize(a) = @a = a
  attr_reader :a
  def ==(o) = self.class == o.class && a == o.a
end
x = LM.new([1]); y = LM.new([1]); z = LM.new([2])
p x == y, x == z, x != y, [x].include?(y), [z, x].index(y), [x, z].rindex(y), [x] == [y], [x] == [z], [x].count(y)
p({ a: x } == { a: y }, { a: x }.value?(y), { a: x }.key(y), [x].include?(1), [1, "a", nil].include?(x))
p((Class.new { include x }).included_modules.include?(y), [z, x].delete(y).equal?(y), [[x, 1]].assoc(y)&.last, [[1, x]].rassoc(y)&.first)
p [x] - [y] == [], [x, y].uniq.size, ([x] | [y]).size

class Never
  def self.==(o) = (puts "asked"; false)
end
class Any
  def self.==(o) = :yes
end
p [Never].include?(Never), [Never].include?(Any), [Any].include?(3), [Any] == [String], [Any].index(nil), [String].include?(Any)
module Mod
  def self.==(o) = o == :mod
end
p [Mod].include?(:mod), [Mod, String].index(String), [String, Integer].index(Integer), [String].include?(Integer)
class Raises
  def self.==(o) = raise("no")
end
begin
  [Raises].include?(1)
rescue => e
  p e.message
end
class Undef
  class << self
    undef_method :==
  end
end
begin
  p [Undef].include?(1)
rescue NoMethodError => e
  p e.class
end
h = { x => 1 }
p h[y], h.key?(y), h[x], [x].eql?([y]), [[x]] - [[y]] == [], ([x] & [y]).size
# eql? of a class whose == takes everything
class TakesAll
  def self.==(other) = true
end
[nil, 5, "s", String, TakesAll].each { |x| p [TakesAll == x, TakesAll.eql?(x), [TakesAll].eql?([x]), {k: TakesAll}.eql?({k: x})] }
# an == that changes the Array while count goes over it
class Changes < Module
  attr_accessor :act
  def ==(other) = (@act&.call; @act = nil; other == :hit)
end
[->(a) { a << Changes.new << :hit }, ->(a) { a.clear }, ->(a) { a.pop(3) }].each do |act|
  [:hit, nil].each do |x|
    a = Array.new(5) { Changes.new }
    a[1].act = -> { act.call(a) }
    p [a.count(x), a.size]
  end
end
# a number asks the argument, which can change the Array too
class Asked
  def initialize(&act) = @act = act
  def ==(other) = (@act&.call; @act = nil; true)
end
a = [1, 2, 3]
p a.count(Asked.new { a << 4 << 5 }), a.size
a = [1, 2, 3]
p a.count(Asked.new { a.clear }), a.size
# which side is asked, and what asks none
Yes = Class.new { def self.==(other) = true }
Other = Class.new
p({ Yes => 1 }.assoc(Other), { Other => 1 }.assoc(Yes), { 1 => Yes }.rassoc(Other), { 1 => Other }.rassoc(Yes))
p({ k: Yes } <= { k: Other }, { k: Other } <= { k: Yes }, { k: Yes } >= { k: Other }, { k: Other } >= { k: Yes })
p [Yes] <=> [Other], [Other] <=> [Yes], [Yes] <=> [Yes], [Yes] <=> [5]
p [5].include?(Yes), [5] == [Yes], [1.5].index(Yes), [5].eql?([Yes]), { k: 5 }.eql?({ k: Yes }), [Yes].intersect?([5])
$count = 0
Shorter = Class.new { def self.==(other) = ($list.replace([Other]) if ($count += 1) == 2; false) }
$list = [Shorter] * 5
p $list.rindex(Other)
