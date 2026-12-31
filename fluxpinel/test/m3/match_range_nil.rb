match = /b(.)/.match("abc")
[0..1, 1.., 2..9, 3..9, -1..1, -3..1, 3...3].each do |range|
  groups = match[range]
  p [groups, groups.nil?, groups == nil, groups.class]
end
