# JSON.load builds a Struct's class by the json_create the class answers, as
# json does: json/add/struct's by default, its own where it has one, and none
# where it took that away.
require "json"

Early = Struct.new(:a)
require "json/add/struct"
Pair = Struct.new(:a, :b)
Sub = Class.new(Pair)
module Deep
  In = Struct.new(:z)
end
class Longer < Struct.new(:a, :b)
  def initialize(a, b = 9) = super
end
class Own < Struct.new(:a)
  def self.json_create(o) = new(o["v"][0] * 2)
end
class Not < Struct.new(:a)
  def self.json_creatable? = false
end
Gone = Struct.new(:a) do
  class << self
    undef_method :json_create
  end
end

def load(name, *v) = JSON.load(JSON.generate({ "json_class" => name, "v" => v }), nil, create_additions: true)

p load("Early", "x").a, load("Pair", 1, "y").to_a, load("Sub", 2).class
p load("Deep::In", 5).z, load("Longer", 6).to_a, load("Own", 7).a
p load("Not", 7), load("Gone", 7)
p JSON.parse(JSON.generate([Early.new(1), Deep::In.new("k")]), create_additions: true).map(&:to_a)
at = Object.const_set(["Made", "Late"].join, Struct.new(:q))
p load(at.name, 8).q
p Early.new(3).a + 1
