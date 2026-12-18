# A macro loop over a table of tuples whose Hash overrides a keyword the
# call also writes (`default: 1, **opts`): the last of the key wins, as the
# call's keywords would have it, and the key keeps its first place (the
# keys a keyword rest lists), past no splat or computed key that may give
# the key itself.
module Params
  def param(name, default: nil)
    attr_accessor(name) unless default == :skip
  end
end
TABLE = [[:a, {default: :skip}], [:b, {default: 2}]]
class C
  extend Params
  TABLE.each { |n, opts| param(n, default: 1, **opts) }
end
p C.instance_methods(false).sort

class D
  def self.capture(**kw) = kw.keys
  def self.whole(**kw) = kw
  def self.extra = {a: 2}
  def self.key = :a
  [[:a, {b: 2, a: 3}]].each { |n, opts| attr_reader n; p capture(a: 1, **opts) }
  [[:z, {a: 3, b: 4}]].each { |n, opts| attr_reader n; p whole(a: 1, **extra, **opts) }
  [[:y, {a: 3, b: 4}]].each { |n, opts| attr_reader n; p whole(a: 1, "#{key}": 2, **opts) }
end
p D.instance_methods(false).sort
