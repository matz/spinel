# A send of each with a block to the Enumerator a blockless call answers runs
# that call with the block, as a written each does: each_with_object's memo,
# each_with_index's receiver, map's mapped values.
p((1..3).each_with_object(0).__send__(:each) { |i, acc| })
p([1, 2].each_with_object([]).send(:each) { |i, acc| acc << i * 10 })
p((1..3).each_with_index.send(:each) { |i, j| })
p((1..3).map.public_send(:each) { |i| i * 2 })
p([3, 4].each_slice(1).send(:each) { |s| })
