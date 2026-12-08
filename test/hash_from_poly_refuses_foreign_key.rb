# The snapshot is hand-written: CRuby's Hash holds every key, so it cannot come from reference Ruby.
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
