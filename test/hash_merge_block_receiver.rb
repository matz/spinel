# Updating through a container writes to the original hash.
h = {1 => 2}
items = [h, 1]
p items[0].update({1 => 3}, {1 => 4}) { |_, old, value| [old, value] }
p h

# A Proc's argument is another reference to its caller's hash.
change = proc do |target|
  target.merge!({1 => 3}, {1 => 4}) { |_, old, value| [old, value] }
end
q = {1 => 2}
p change.call(q)
p q

# A write after construction can also introduce the receiver, even
# through a second reference to the Array.
later = {1 => 2}
pushed = [1]
pushed.push(later)
p pushed[1].update({1 => 3}, {1 => 4}) { |_, old, value| [old, value] }
p later

another = {1 => 2}
rows = [1]
other = rows
other << another
p rows[1].merge!({1 => 3}, {1 => 4}) { |_, old, value| [old, value] }
p another

# A gap adds nil slots without losing the source of the final element.
gap = {"k" => 1}
slots = [0]
slots[2] = gap
slots[2].merge!({"k" => 2}) { |_, old, value| [old, value] }
p slots[1], gap

# A splat hands the Proc the same mutable Hash as a direct call.
f = ->(t) { t.merge!({"k" => 2}) { |_, old, value| [old, value] } }
first = {"k" => 1}
args = [first]
f.call(*args)
p first
second = {"k" => 3}
args[0] = second
f.call(*args)
p second

# The container and the Hash stored later may have different layouts.
nested = {"k" => 1}
rows2 = [[0]]
rows2[0][0] = nested
rows2[0][0].merge!({"k" => 2}) { |_, old, value| [old, value] }
p nested

member = {"k" => 3}
holders = {slot: 0}
holders[:slot] = member
holders[:slot].merge!({"k" => 4}) { |_, old, value| [old, value] }
p member
