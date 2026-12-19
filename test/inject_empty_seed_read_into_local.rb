# inject([]) whose block also reads the accumulator into a local: the
# accumulator is the Array the seed starts, not an element of the receiver.
s = 0
3.times { |k| s += (0...5).inject([]) { |acc, i| x = (acc << i * k if i.odd?); acc }.sum }
p s

p((0...5).inject([]) { |acc, i| x = (acc << i if i.odd?); acc })
p([0, 1, 2, 3].inject([]) { |acc, i| x = (acc << i if i.odd?); acc })
p((0...5).inject([]) { |acc, i| y = acc; acc << i; acc })
p([1, 2].inject([]) { |acc, i| y = acc; acc })
p((0...3).inject([]) { |acc, i| x = (acc << i); p x.size; acc })
p([1, 2].inject([0]) { |acc, i| y = acc; acc })
p((1..3).inject([]) { |acc, i| acc << "s#{i}"; acc })
