# A dispatch on an object held as its base class takes arms only for the
# classes that can reach the call. Each case has its own factory and call
# site, so its class facts are its own.

class Model
  def initialize(w) = @w = w
  def score(x) = x * @w
end

class Bcf < Model
  def score(x) = x * @w + 1
end

class TLearner < Model
  def score(x) = x - @w
end

class Late < Model
  def score(x) = 1000 + x
end

class Plain < Model
end

module Boost
  def score(x) = 6000 + x
end

Anon = Class.new(Model) { def score(x) = 77 }

def total(ms)
  s = 0
  ms.each { |m| s += m.score(3) }
  s
end

# only the two subclasses reach the call
# @rbs (Integer) -> Model
def plain(i) = i.even? ? Bcf.new(i) : TLearner.new(i)
ms1 = []
6.times { |i| ms1 << plain(i) }
s = 0
ms1.each { |m| s += m.score(3) }
p s

# the base's own objects reach it too
# @rbs (Integer) -> Model
def with_base(i) = i % 3 == 0 ? Model.new(i) : Bcf.new(i)
ms2 = []
6.times { |i| ms2 << with_base(i) }
s = 0
ms2.each { |m| s += m.score(3) }
p s

# a subclass reached through const_get and send
# @rbs (Integer) -> Model
def by_name(i) = i.even? ? Object.const_get(:Late).new(i) : Late.send(:new, i)
ms3 = []
6.times { |i| ms3 << by_name(i) }
s = 0
ms3.each { |m| s += m.score(3) }
p s

# objects with a singleton score: def, define_singleton_method, extend
# @rbs (Integer) -> Model
def by_def(i)
  b = Bcf.new(i)
  def b.score(x) = 500 + x if i == 1
  b
end
ms4 = []
6.times { |i| ms4 << by_def(i) }
s = 0
ms4.each { |m| s += m.score(3) }
p s

# @rbs (Integer) -> Model
def by_define(i)
  b = TLearner.new(i)
  b.define_singleton_method(:score) { |x| 4000 + x } if i == 3
  b
end
ms5 = []
6.times { |i| ms5 << by_define(i) }
s = 0
ms5.each { |m| s += m.score(3) }
p s

# @rbs (Integer) -> Model
def by_extend(i)
  b = Bcf.new(i)
  b.extend(Boost) if i == 5
  b
end
ms6 = []
6.times { |i| ms6 << by_extend(i) }
s = 0
ms6.each { |m| s += m.score(3) }
p s

# an anonymous subclass and one that inherits score
# @rbs (Integer) -> Model
def unnamed(i) = i.even? ? Anon.new(i) : Plain.new(i)
ms7 = []
6.times { |i| ms7 << unnamed(i) }
s = 0
ms7.each { |m| s += m.score(3) }
p s

# copies: dup, clone, Marshal, allocate
# @rbs (Integer) -> Model
def copied(i)
  case i % 4
  when 0 then Bcf.new(i).dup
  when 1 then TLearner.new(i).clone
  when 2 then Marshal.load(Marshal.dump(Bcf.new(i)))
  else Bcf.allocate.tap { |b| b.instance_variable_set(:@w, 9) }
  end
end
ms8 = []
6.times { |i| ms8 << copied(i) }
s = 0
ms8.each { |m| s += m.score(3) }
p s

# nil among them
# @rbs (Integer) -> Model?
def maybe(i) = i == 4 ? nil : Bcf.new(i)
ms9 = []
6.times { |i| ms9 << maybe(i) }
begin
  s = 0
  ms9.each { |m| s += m.score(3) }
  p s
rescue NoMethodError => e
  puts e.message
end

# through a method's parameter
p total([Bcf.new(1), TLearner.new(2), Late.new(3)])

# read back out of a blockless to_h
# @rbs (Integer) -> Model
def from_pairs(i) = [[i, i.even? ? Bcf.new(i) : TLearner.new(i)]].to_h[i]
ms10 = []
6.times { |i| ms10 << from_pairs(i) }
s = 0
ms10.each { |m| s += m.score(3) }
p s

# one made here, the other read back out of a blockless to_h
# @rbs (Integer) -> Model
def half_pairs(i) = i.even? ? Bcf.new(i) : [[1, Late.new(i)]].to_h[1]
ms11 = []
6.times { |i| ms11 << half_pairs(i) }
s = 0
ms11.each { |m| s += m.score(3) }
p s

# a table built by to_h, read through a declared method
class Registry
  # @rbs @by_id: Hash[Integer, Model]
  def initialize(pairs) = @by_id = pairs.to_h
  # @rbs (Integer) -> Model
  def [](id) = @by_id.fetch(id)
end
reg = Registry.new([[1, Bcf.new(1)], [2, TLearner.new(2)], [3, Late.new(3)]])
s = 0
[1, 2, 3].each { |i| s += reg[i].score(5) }
p s
