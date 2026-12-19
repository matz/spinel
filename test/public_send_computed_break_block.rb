# A computed name sent with a block that can break: the arms of names
# the receiver has no method for raise, with no value to box.
def name = [:transform_keys, :find_index][ARGV.size]
h = {a: 1}
p h.public_send(name) { |x| break 5 if ARGV.size > 99; x.to_s }
p h.public_send(name) { |x| break (1..) if ARGV.size > 99; x.to_s }
