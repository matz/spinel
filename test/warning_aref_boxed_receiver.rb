# Warning's [] and []= reached through a value that may hold another kind
# set and read the same category flags as the calls written on Warning.
k = [Warning, "s"][0]
k[:deprecated] = true
puts "done"
p k[:deprecated]
p Warning[:deprecated]
k[:deprecated] = false
p k[:deprecated]
p Warning[:deprecated]
w = [Warning, 1][0]
p w[:experimental]
c = [:experimental, 1][0]
w[c] = false
p w[c]
p Warning[:experimental]
w[c] = true
begin
  k["deprecated"]
rescue TypeError => e
  p e.message
end
begin
  k["deprecated"] = true
rescue TypeError => e
  p e.message
end
begin
  k[:nope]
rescue ArgumentError => e
  p e.message
end
