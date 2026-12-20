# spinel: int64
# A scalar can be represented by a box without yielding multiple values.
1r.step(2r, 1r) do |value, *tail|
  p value, tail
  tail << :used
end
(1..2).step(1r) { |value, *tail| p value, tail }
(2**65).step(2**65 + 1, 1) { |value, *tail| p value, tail }
1r.step(2r, 1r) { |*all| p all }
3.times { |value, *tail| p value, tail }
1r.step(1r) { |value = 9, *tail| p value, tail }
1r.step(1r) { |*tail, value| p value, tail }
1r.step(2r) do |value, *tail, count: 3, **options|
  p value, tail, count, options
  options[:seen] = value
end
1r.step(1r) { |x, unused: (p :default), **| p x }
1r.step(2r) do |value, *tail, copy: tail|
  p copy
  tail << value
end
1r.step(2r) do |value, *tail, copy: tail|
  copy = [1]
  p copy
end
