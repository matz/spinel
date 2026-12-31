def literals
  [:plain, :"with space", :"é", %s(x), :"", :"a\0b", :"a\0c"]
end
first = literals
GC.start
p first, literals, first == literals
p first.map(&:object_id) == literals.map(&:object_id)
3.times { |i| p [:"item#{i}", :item] }
