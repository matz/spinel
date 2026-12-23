# flat_map, filter_map, group_by and min_by with a block argument that is
# always nil are the blockless calls: an Enumerator over the receiver,
# walked when it is used.
class E
  def each
    puts "each called"
    yield 1
    yield 2
  end
end

pr = nil
e = E.new.to_enum
x = e.flat_map(&pr)
puts "made flat_map"
p x.class, x.to_a
x = e.filter_map(&pr)
puts "made filter_map"
p x.class, x.to_a
x = e.group_by(&pr)
puts "made group_by"
p x.class, x.to_a
x = e.min_by(&pr)
puts "made min_by"
p x.class, x.to_a

[[3, 1, 2], 1..3, {a: 1, b: 2}].each do |r|
  p r.flat_map(&pr).class
  p r.filter_map(&pr).class
  p r.group_by(&pr).class
  p r.min_by(&pr).class
  p r.flat_map(&pr).to_a
  p r.min_by(&pr).to_a
end
