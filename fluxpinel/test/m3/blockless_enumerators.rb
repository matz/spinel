# partition, group_by, transform_keys and transform_values with no block
# answer an Enumerator that calls the method when a block reaches it
def show(e) = p(e.class, e.size, e.inspect)

h = {a: 1, b: 2, c: 3}
[[h, %i[transform_keys transform_values partition group_by]], [[3, 1, 2], %i[partition group_by]],
 [1..4, %i[partition group_by]]].each do |r, names|
  names.each do |m|
    e = r.public_send(m)
    show e
    p e.each { |x| x.hash.odd? && false }.class, e.next, e.to_a, e.to_set, e.map { |x| x }
    p e.to_h { [_1, 1] }
  end
end
p h.transform_keys.each { |k| k.to_s }, h.transform_values.with_index.map { |v, i| v * i }
p h.partition.each { |_, v| v.odd? }, h.group_by.each { |_, v| v.odd? }
p h.freeze.transform_keys.size
p (1..).partition.size, (1...1).group_by.size, [].partition.size

# with_index, each_with_index and with_object pass the block's value back,
# through further calls with no block too
a = [1, 2]
p a.partition.with_index { |x, i| i == 0 }
p a.partition.each_with_index { |x, i| i == 0 }
p a.partition.with_index(1) { |x, i| i == 1 }
p a.partition.with_object(:m) { |x, m| x == 1 }
p a.partition.with_object([]) { |x, o| o << x }
p a.partition.with_index.each { |x, i| i == 0 }
p a.group_by.each_with_index.each { |x, i| i }
p a.group_by.with_index(1).each { |x, i| i }
p a.partition.with_index.with_index { |(x, i), j| j == 0 }
p a.partition.with_index.with_object(:o).each { |(x, i), o| i == 0 }
p a.partition.with_object(:m).each { |x, m| x == 1 }
e = a.partition.with_index
p e.size, e.to_a, e.next, e
p a.enum_for(:partition).with_index.each { |x, i| i == 0 }
p a.enum_for(:each_slice, 1).with_index.to_a

# the Enumerator of a method which can stop early keeps its values
p [3, 1].enum_for(:find).with_index.to_set, [3, 1].enum_for(:find).with_index.to_a

# the size of an Array subclass
class L < Array; end
p L[1, 2].partition.size, L[1, 2].partition.each(&:odd?)
