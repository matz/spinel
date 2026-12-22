# A blockless Enumerable call made by public_send, send or __send__ with a
# literal name, followed by .each with a block, runs the block as the call's.
h = {b: 2, a: 1, c: 3}
p h.public_send(:min_by).each { |k, v| v }
p h.public_send(:max_by).each { |k, v| v }
p h.send(:min_by).each { |k, v| -v }
p h.__send__(:max_by).each { |k, v| -v }
p h.public_send(:group_by).each { |k, v| v.odd? }
p h.public_send(:partition).each { |k, v| v.odd? }
p h.public_send(:find).each { |k, v| v > 1 }
p h.public_send(:sort_by).each { |k, v| -v }
p h.min_by.each { |k, v| v }
p [3, 1, 2].public_send(:min_by).each { |x| -x }
p [3, 1, 2].public_send(:group_by).each(&:odd?)
