# Stores into a Hash a private getter answers, `def store = (@store ||= {})`
# or a plain `@store` read: a key of another kind, a merge! and a
# transform_keys! (spliced back with replace) widen the Hash it holds.
class Bag
  def put = store["s"] = 2
  def tk = store.transform_keys! { |k| k.to_s }
  def get = store
  private
  def store = (@store ||= {a: 1, b: 2})
end
b = Bag.new
p b.put
p b.get
p Bag.new.tk

class Box
  def initialize = @h = {a: 1}
  def tk = h.transform_keys! { |k| [k] }
  def mg = h.merge!({"z" => 2.5})
  private
  def h = @h
end
p Box.new.tk
p Box.new.mg

class Memo
  def tk = cache.transform_keys!(&:to_s)
  private
  def cache = (@cache ||= {x: 1})
end
p Memo.new.tk
