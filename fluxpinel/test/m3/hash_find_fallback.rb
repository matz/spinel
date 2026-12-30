# A fallback can add a key after find finishes walking the Hash.
h = { a: 1 }
p h.find(-> { h[:b] = 2 }) { false }, h
p h.detect(-> { h[:c] = 3 }) { false }, h
p h.find(-> { raise }) { |key, _| key == :a }
p({}.find(-> { :empty }) { raise })
# An enclosing walk still prevents additions.
begin
  h.each { h.find(-> { h[:d] = 4 }) { false } }
rescue RuntimeError => e
  puts e.message
end
h[:e] = 5
p h
