# A constant holding a Hash of lambdas, a Struct class or a literal that no
# reached code reads is not built; one that reached code reads, directly or
# through another such constant, still is.
module Conv
  def self.to_i(f) = Integer(f) rescue f
  def self.up(f) = f.upcase
  def self.never(f) = f * 3
end
module Lib
  Info = Struct.new(:index, :line)
  Table = { integer: ->(f) { Conv.to_i(f) }, up: ->(f) { Conv.up(f) }, all: [:integer, :up] }
  Unused = { never: ->(f) { Conv.never(f) }, list: [1, 2.5, "s", :t, nil, true] }
  INT = Table[:integer]
  UNREAD_INT = Unused[:never]
  Enc = Encoding::UTF_8
  Re = /\A\d+\z/
  class User
    def run(x) = INT.call(x)
    def info = Info.new(1, 2)
  end
  def self.dead_m = Unused[:never].call("q")
end
u = Lib::User.new
p u.run("12")
p u.run("ab")
p Lib::Table[:up].call("abc")
p Lib::Table[:all]
p u.info
p u.info.to_a

class Box
  Defaults = { size: 3, name: "box", conv: ->(v) { v.to_s * 2 } }
  Pair = Struct.new(:l, :r)
  def self.make = Pair.new(Defaults[:size], Defaults[:name])
end
H3 = { x: ->(v) { v + 1 } }
X3 = H3[:x]
def go3 = X3.call(41)
p go3
p Box.make
p Box.make.l
