# --ext-class fixture: the members of a Struct and of a Data, which a host
# reads, stores and copies through the record of the class
# (sp_ext_record_of, methods_rec_host.c): a class under a Struct whose
# reader the program defines again, a Data with an initialize of its own,
# and a class with no members.
module ExtRec
  Pair = Struct.new(:left, :right)
  Point = Data.define(:x, :label)

  class Box < Struct.new(:w, :tag)
    def tag = "<#{super}>"
  end

  Price = Data.define(:amount, :unit) do
    def initialize(amount:, unit: "yen") = super
  end

  class Plain
    def initialize = @n = 1
    attr_reader :n
  end

  #: () -> untyped
  def self.pair = Pair.new([1, 2], "r")

  #: () -> untyped
  def self.point = Point.new(x: 3, label: "p")

  #: () -> untyped
  def self.box = Box.new(4, "t")

  #: () -> untyped
  def self.price = Price.new(amount: 5)

  #: () -> untyped
  def self.plain = Plain.new
end
