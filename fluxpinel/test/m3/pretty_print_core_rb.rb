# require "pp.rb" loads what require "pp" loads
require "pp.rb"

class Wrap
  def initialize(v) = @v = v
  def pretty_print(q) = @v.pretty_print(q)
end

pp Wrap.new([1, "a"])
p require("pp")
