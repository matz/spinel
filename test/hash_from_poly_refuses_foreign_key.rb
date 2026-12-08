# spinel: not-cruby -- CRuby keeps every key of the Hash; Spinel refuses a key of another kind with TypeError
# A boxed Hash converted into a String-keyed slot is refused with TypeError
# for a key of another kind, rather than having the key turned into its
# to_s (#14275). The Symbol `:dup` keeps the store from widening the literal.
class Hash
  def dup
    r = super
    r[:dup] = true
    r
  end
end
begin
  p({}.dup)
rescue TypeError => e
  puts "TypeError: #{e.message}"
end
