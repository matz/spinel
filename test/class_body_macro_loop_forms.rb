# A class method a class body calls that defines methods in a loop over a
# constant's list, over a Hash's pairs or over Arrays taken apart, and that
# leaves a round, or the loop, early.
class Level
  NAMES = %i[debug info warn]
  FROZEN = %i[low high].freeze
  CODES = { ok: 200, gone: 410 }.freeze
  def self.setup
    NAMES.each_with_index { |n, i| define_method("#{n}?") { @level <= i } }
    FROZEN.each { |n| define_method(n) { n } }
    CODES.each { |n, code| define_method(n) { code } }
  end
  def self.last_in_method = NAMES.each { |n| define_method("#{n}_name") { n } }
  setup
  last_in_method
  def initialize(l) = @level = l
end
l = Level.new(1)
p l.debug?, l.info?, l.warn?, l.low, l.high, l.ok, l.gone, l.debug_name, l.warn_name

class Conf
  def self.settings(**defs)
    defs.each { |name, default| define_method(name) { @v.fetch(name, default) } }
  end
  def self.labels(**defs)
    defs.each_pair { |name, text| define_method("#{name}_label") { "<#{text}>" } }
  end
  settings width: 80, on: nil
  labels width: "Width", on: "On"
  def initialize(v = {}) = @v = v
end
p Conf.new.width, Conf.new({ width: 3 }).width, Conf.new.on, Conf.new.width_label, Conf.new.on_label

class Pairs
  def self.make(*rows)
    rows.each { |n, v, w| define_method(n) { [n, v, w] } }
  end
  make [:a, 1, 2, 3], [:b, nil], :c
end
p Pairs.new.a, Pairs.new.b, Pairs.new.c

class Early
  def self.one(n) = define_method("#{n}_one") { n }
  def self.make(*names)
    names.each do |n|
      next if n == :skip
      break if n == :stop
      one(n)
      if n == :a
        define_method(n) { 1 }
        next
      end
      twin = n
      define_method(n) { twin }
      [1, 2, 3].each do |k|
        next if k == 1
        break if k == 3
        define_method("#{n}#{k}") { [n, k] }
      end
    end
  end
  def self.accessors(*names)
    names.each do |n|
      next if n == :skip
      attr_accessor n
    end
  end
  make :a, :skip, :b, :stop, :c
  accessors :x, :skip, :y
end
e = Early.new
e.y = 5
p e.a, e.b, e.a_one, e.b_one, e.b2, e.x, e.y
p %i[skip stop c b1 b3 a2].map { |n| e.respond_to?(n) }
