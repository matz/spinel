# Adjacent runs use the elements already yielded to the predicate.
xs = [1, 2, 3, 4]
p xs.slice_when { |a, b| xs.shift if a == 1; false }.to_a

xs = [1, 2, 3, 4]
p xs.chunk_while { |a, b| xs.shift if a == 1; next false if a == 1; true }.to_a

# A guarded to_a still consumes the adjacent pairs.
xs = [1, 2, 3, 4]
p xs.slice_when { |a, b| xs.shift if a == 1; false }&.to_a

xs = [1, 2, 3]
visits = 0
runs = xs.slice_when do |a, b|
  xs << 4 if a == 1 && xs.size == 3
  visits += 1 if b == 4
  false
end&.to_a
p runs
p visits

# An early next supplies the predicate's value, including Ruby-truthy zero.
p [1, 2, 3].slice_when { |a, b| next true if a == 1; false }.to_a
p [1, 2, 3].slice_when { |a, b| next 0 if a == 1; next nil }.to_a

# A held String keeps its identity and survives replacement and collection.
strings = [+"a", +"b", +"c"]
saved = strings[1]
runs = strings.slice_when do |a, b|
  strings[1] = +"replacement" if a == "a"
  GC.start
  false
end.to_a
p runs
p runs[0][1].equal?(saved)

# Inspecting the size does not reach a predicate for an appended element.
values = [1, 2, 3]
enumerator = values.slice_when do |a, b|
  values << 4 if a == 1
  raise "late predicate" if b == 4
  true
end
p enumerator.size
