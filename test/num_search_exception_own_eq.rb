# A number, and a search of numbers in an Array or a Hash, asks a rescued exception for its own ==.
class My < StandardError
  def ==(o) = true
end
class No < StandardError; end
[My, No].each do |k|
  raise k
rescue => e
  p 1 == e, 1 != e, 1 === e, 1.5 == e, (2**70) == e
  p [1, 2].include?(e), [1, 2].count(e), [1, 2].index(e), [1, 2].rindex(e), [1.5].member?(e), [1.5].find_index(e)
  p({ a: 1 }.value?(e), { a: 1 }.has_value?(e), { a: 1 }.key(e), { a: 1.5 }.key(e))
  a = [1, 2]
  p a.delete(e).class, a
end
