# A slot that sees objects of two subclasses of one class is typed that
# class: a local, an ivar, a method's answer, an Array's elements, a nil
# beside them, and the nearest shared class of a deeper pair. Calls on it
# run each object's own method. Struct and Exception families stay boxed.
class Model
  attr_reader :w
  def initialize(w) = @w = w
  def score(x) = x * @w
  def name = "model"
end

class Bcf < Model
  def score(x) = super + 1.0
  def name = "bcf"
end

class TLearner < Model
  def score(x) = x - @w
  def name = "tl"
end

class DeepBcf < Bcf
  def name = "deep"
end

def fit(kind, w)
  m = kind == :bcf ? Bcf.new(w) : TLearner.new(w)
  m
end

class Holder
  attr_reader :model
  def initialize = @model = nil
  def use(kind) = @model = fit(kind, 2.0)
end

ms = [fit(:bcf, 2.0), fit(:tl, 0.5)]
total = 0.0
ms.each { |m| total += m.score(3.0) }
p total
p ms.map(&:name)
p ms.map { |m| m.w }

h = Holder.new
p h.model.nil?
h.use(:tl)
p [h.model.name, h.model.score(1.0)]
h.use(:bcf)
p [h.model.name, h.model.score(1.0), h.model.class]

# a nil beside the two
best = nil
ms.each { |m| best = m if best.nil? || m.score(1.0) > best.score(1.0) }
p best.name

# the nearest shared class: Bcf for DeepBcf and Bcf, Model for DeepBcf and TLearner
def pair(i) = i.zero? ? DeepBcf.new(1.0) : Bcf.new(1.0)
def far(i) = i.zero? ? DeepBcf.new(1.0) : TLearner.new(1.0)
p [pair(0).name, pair(1).name, pair(0).score(2.0)]
p [far(0).name, far(1).name, far(1).score(2.0)]
p [pair(0).is_a?(Bcf), far(1).is_a?(Bcf), far(0).is_a?(Model)]

# a Struct family and an Exception family stay as they were
Pt = Struct.new(:x)
class Pt2 < Pt
  def x2 = x * 2
end
class Pt3 < Pt
  def x2 = x * 3
end
s = [Pt2.new(1), Pt3.new(1)].map(&:x2)
p s

class AppError < StandardError; end
class NotFound < AppError; end
class Denied < AppError; end
e = [1, 2].map { |i| i == 1 ? NotFound.new("nf") : Denied.new("dn") }
p e.map { |x| [x.class, x.message] }
begin
  raise e[1]
rescue AppError => err
  p err.message
end

# subclasses with an initialize of their own, the class with none
class Shape
  def area = 0
end
class Sq < Shape
  def initialize(s) = @s = s
  def area = @s * @s
end
class Tri < Shape
  def initialize(b) = @b = b
  def area = @b * 2
end
def shape(i) = i.even? ? Sq.new(i + 2) : Tri.new(i + 2)
p [shape(0).area, shape(1).area, shape(1).class]
