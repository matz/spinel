# A class macro that defines a class method of the block it is given.
class Rec
  @rows = [3, 1, 2]
  def self.rows = @rows
  def self.scope(name, &blk) = define_singleton_method(name, &blk)
  def self.finder(name, &blk) = define_singleton_method("by_#{name}", &blk)
  scope(:big) { rows.select { |x| x > 1 } }
  finder(:value) { |v, *rest, exact: true| [name, exact ? @rows.include?(v) : rest] }
end

class Kid < Rec
  def self.rows = [9, 0]
  scope(:small) { rows.select { |x| x < 1 } }
end
p Rec.big, Kid.big, Kid.small, Rec.respond_to?(:small)
p Rec.by_value(3), Rec.by_value(4), Rec.by_value(4, 5, exact: false)

# from a `class << self`, over a method of the class's own
class Conf
  class << self
    def opt(name, &blk) = define_singleton_method(name, &blk)
  end

  def self.mode = "plain"
  p mode
  opt(:mode) { "set" }
  p mode
end
p Conf.mode

# the block of an instance's method and of the class's
class Both
  def self.both(name, &blk)
    define_method(name, &blk)
    define_singleton_method(name, &blk)
  end
  both(:who) { |x| [self.class, x] }
end
p Both.new.who(1), Both.who(2)

# a module's own
module Util
  def self.fn(name, &blk) = define_singleton_method(name, &blk)
  fn(:twice) { |x| x * 2 }
end
p Util.twice(4)
