# json's #to_json of a core value: a Method captured from it, and a call
# with a block (which it leaves unused) on a value held boxed.
require "json"
p 12.method(:to_json).call
p "a".method(:to_json).call
p [1, "x"].method(:to_json).call
p({a: 1}.method(:to_json).call)
p nil.method(:to_json).call
p 1.5.method(:to_json).call { }
vals = [1, "x", [2], {k: 3}, nil]
vals.each { |v| p v.to_json { } }
class Pt
  def initialize(x) = @x = x
  def to_json(*) = block_given? ? yield(@x) : "pt"
end
[Pt.new(4), 5].each { |v| p v.to_json { |x| "got #{x}" } }
