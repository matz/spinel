# The methods of Enumerable with no block on an Enumerator: the Array of
# the elements answers max, min, minmax, sort, tally, uniq, zip, drop,
# reverse_each and the predicates.

e = [3, 1, 2].each
w = [3, 1, 2].each_with_index
%i[max min sum sort minmax first count to_a tally uniq reverse_each min_by max_by sort_by sum include? find_index each_slice each_cons zip group_by partition inject reduce take drop flat_map chunk_while slice_when filter_map none? one? all? any? entries lazy cycle to_set].each do |m|
  r = begin
    case m
    when :min_by, :max_by, :sort_by, :group_by, :partition, :flat_map, :filter_map, :find_index then e.send(m) { |x| -x }
    when :include?, :take, :drop, :each_slice, :each_cons, :first then e.send(m, 2).then { |v| v.respond_to?(:to_a) && !v.is_a?(Array) ? v.to_a : v }
    when :inject, :reduce then e.send(m, :+)
    when :zip then e.zip([1, 2, 3])
    when :chunk_while, :slice_when then e.send(m) { |a, b| a < b }.to_a
    when :lazy then e.lazy.map { |x| x * 2 }.first(2)
    when :cycle then e.cycle.first(4)
    when :reverse_each then e.send(m).to_a
    when :to_set then e.to_set.size
    else e.send(m)
    end
  rescue NoMethodError => ex
    "NoMethodError #{ex.message[0, 40]}"
  end
  puts "#{m}: #{r.inspect}"
end
p w.max, w.min, w.sort, w.max_by { |x, i| -x }, w.minmax, w.to_a
p e.max(2), e.min(2), e.max { |a, b| b <=> a }, w.max(2)
p({ a: 1, b: 3 }.each.max, { a: 1 }.each_pair.min, (1..4).each.max, (1..4).each_slice(2).max, "ab".each_char.max)
g = Enumerator.new { |y| y << 4 << 9 << 2 }
p g.max, g.min, g.sort, g.minmax, g.tally, g.uniq, g.zip(g), g.drop(1), g.max(2)
p [].each.max, [].each.minmax, [1, 1].each.uniq, [nil, 1].each.all?, [nil].each.none?, [1, nil].each.one?
p [1, 2].each.any?(Integer), [1, 2].each.all?(3), %w[a b].each_with_index.zip([1])
