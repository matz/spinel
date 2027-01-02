# --ext-class fixture: attr writers and Struct members of each kind, which a
# host stores a value of the kind into, and a value of another
# (writers_kind_host.c).
module ExtWriters
  class Leaf
    def initialize = @v = 1
    def inspect = "leaf"
  end

  class All
    attr_accessor :int, :float, :str, :sym, :flag, :list, :map, :leaf, :maybe, :any, :span, :tms, :time, :re, :own

    def initialize
      @int = 1
      @float = 1.5
      @str = "s"
      @sym = :a
      @flag = true
      @list = [1, 2]
      @map = { "k" => 1 }
      @leaf = Leaf.new
      @span = 1..2
      @tms = Process.times
      @maybe = nil
      @maybe = 7 if @int == 1
      @any = 1
      @any = "one" if @int == 2
      @time = Time.at(0).utc
      @re = /a/
      @own = [1, 2]
      @own = nil if @int == 2
    end
  end

  Pair = Struct.new(:left, :right)
  Point = Data.define(:x, :label)
  Speed = Data.define(:v)

  # fields with no writer, which a host stores in by name
  class Hidden
    def initialize
      @float = 1.5
      @sym = :a
      @map = { "k" => 1 }
      @span = 1..2
      @none = nil
    end

    def none = @none
    def unset = @unset
    def all = [@float, @sym, @map, @span, @none]
  end

  #: () -> untyped
  def self.all = All.new

  #: () -> untyped
  def self.point = Point.new(x: 3, label: "p")

  #: () -> untyped
  def self.speed = Speed.new(v: 1.5)

  #: () -> untyped
  def self.hidden = Hidden.new

  #: () -> untyped
  def self.pair = Pair.new([1, 2], "r")
end
