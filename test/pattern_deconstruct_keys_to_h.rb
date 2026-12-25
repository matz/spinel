# A #deconstruct_keys whose keys parameter (the pattern's Array of keys, or
# nil for **rest) is walked by to_h or each_with_object.
class Only
  def deconstruct_keys(keys) = (keys ? keys.to_h { |k| [k, k.to_s] } : {any: 1})
end
class Memo
  def deconstruct_keys(keys) = keys.each_with_object({}) { |k, h| h[k] = k.size }
end
p(case Only.new
  in Only(foo:) then foo
  else :no
  end)
p(case Only.new
  in {any:, **rest} then [any, rest]
  else :no
  end)
p(case Only.new
  in {foo: String => x, bar:} then [x, bar]
  else :no
  end)
p(case Memo.new
  in {abc:, de:} then [abc, de]
  else :no
  end)
