# The Enumerator writes to the original Hash even when the caller
# supplied a typed parameter or the receiver came from an Array.
def lengths(h)
  walk = h.transform_values!
  walk.each { |v| v.size }
end

h = {1 => "abc"}
p lengths(h), h
rows = [{2 => "abcd"}]
walk = rows[0].transform_values!
walk.each { |v| v.size }
p rows

def change_keys(h)
  walk = h.transform_keys!
  walk.each { |k| k.to_s }
end
numbers = {3 => 4}
p change_keys(numbers), numbers
