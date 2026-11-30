stop = false
groups = [1, 2, 3].slice_when do |left, right|
  raise "overread" if stop
  true
end
p groups.lazy.take(1).map { |group| stop = true; group }.force
p groups.lazy.take(0).force
stop = false
p groups.lazy.take(1).map { |group| stop = true; group }.each_slice(2).force
