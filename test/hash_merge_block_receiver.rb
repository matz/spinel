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
