class Marker
end

def box(x)
  [x, "z"][0]
end

# Boxed beginless and endless object Ranges when no user <=> is defined.
ends = [nil, Marker.new, Marker.new, nil]
[box(ends[0]..ends[1]), box(ends[2]..ends[3])].each do |r|
  begin
    p r.to_a
  rescue => e
    puts "#{e.class}: #{e.message}"
  end
end

# Boxed Thread-local String keys with embedded NUL bytes stay distinct from
# shorter prefixes and map to the same slot as the matching Symbol.
t = box(Thread.current)
k1 = box("job")
k2 = box("job\0child")
s2 = box(:"job\0child")
t[k1] = 1
t[k2] = 2
p [t[k1], t[k2], t[s2], t.key?(k1), t.key?(k2), t.key?(s2)]
t[s2] = 3
p [t[k1], t[k2], t[s2]]
