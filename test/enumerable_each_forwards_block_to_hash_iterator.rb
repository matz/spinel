# A class whose each hands its block on (`&blk`) to a Hash iterator:
# Enumerable's methods see the Hash's values (or keys) as the elements,
# and a call of the element's method reaches it.

class Rec
  attr_reader :score
  def initialize(score) = @score = score
  def name = "rec#{@score}"
end

class Store
  include Enumerable
  def initialize = @records = {1 => Rec.new(10), 2 => Rec.new(3), 3 => Rec.new(7)}
  def each(&blk) = @records.each_value(&blk)

  def scores = map { |r| r.score }
  def best = max_by { |r| r.score }.name
end

s = Store.new
p s.map { |r| r.score }
p s.map(&:score)
p s.select { |r| r.score > 5 }.size
p s.reject { |r| r.score > 5 }.map(&:name)
p s.partition { |r| r.score > 5 }.map(&:size)
p s.find { |r| r.score < 5 }.name
p s.count { |r| r.score > 5 }
p s.any? { |r| r.score > 9 }
p s.sort_by { |r| r.score }.map(&:name)
p s.min_by { |r| r.score }.name
p s.filter_map { |r| r.name if r.score > 5 }
p s.sum { |r| r.score }
p s.group_by { |r| r.score.odd? }.transform_values { |v| v.map(&:name) }
p s.each_slice(2).map { |a| a.map(&:score) }
p s.scores
p s.best

class KeyStore
  include Enumerable
  def initialize = @records = {Rec.new(4) => 1, Rec.new(8) => 2}
  def each(&blk) = @records.each_key(&blk)
end

k = KeyStore.new
p k.map { |r| r.score }
p k.select { |r| r.score > 5 }.map(&:name)
p k.min_by { |r| r.score }.name
