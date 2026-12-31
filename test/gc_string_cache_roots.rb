# spinel: gc-stress
3.times do |batch|
  24.times do |i|
    key = batch * 24 + i
    raise unless "cached-#{key}".dedup.frozen?
    raise unless :"named_#{key}".name.frozen?
  end
  GC.start
  3.times { 20.times { |i| "garbage-#{i}".dup } }
  n = (batch + 1) * 24
  p n.times.all? { |i| "cached-#{i}".dedup == "cached-#{i}" }
  p n.times.all? { |i| :"named_#{i}".name == "named_#{i}" }
end
