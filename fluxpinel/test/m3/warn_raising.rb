# A Warning.warn that raises, then calls that pass a positional Hash
$stderr = $stdout
def Warning.warn(msg, category: nil)
  raise ArgumentError, "boom #{category.inspect} #{msg.chomp}"
end
Warning[:experimental] = true

def size_of(h) = h.size

3.times do |i|
  begin
    warn "w#{i}", category: :experimental
  rescue ArgumentError => e
    puts e.message
  end
  p size_of({ category: :experimental, i: i })
  p Integer("7", exception: false)
  p [1, 2].sum({}.size)
  p({ category: 1 }.merge({ category: 2 }))
end
begin
  warn "plain"
rescue ArgumentError => e
  puts e.message
end
