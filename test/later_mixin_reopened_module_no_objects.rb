# A later `module Enumerable; include M; end` (Enumerable reopened with a body)
# refused every `x.to_json` on a boxed receiver ahead of it: the check asked the
# module itself, whose chain has no Object, whether it reached M's method
# through Object's earlier include. A module has no object; the classes that
# include it answer.
require "json"
module M
  def to_json(options = nil) = "m"
end
class Bag
  include Enumerable
  def each; yield 1; end
end
module Enumerable
  def index_by = each_with_object({}) { |e, h| h[yield(e)] = e }
end
obj = [1, Bag.new, "s"].sample
puts JSON.generate(obj).size > 0
puts obj.to_json.size > 0
class Object; include M; end; module Enumerable; include M; end
puts JSON.generate(Bag.new)
puts Bag.new.to_json
puts Bag.new.index_by { |e| e }.size
