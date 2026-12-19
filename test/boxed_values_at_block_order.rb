# The receiver is held before the keys. A block pass runs even without keys.
receiver = [ENV, {"key" => "original"}].last
p receiver.values_at((puts "key"; "key"), &(puts "block"; receiver = {"key" => "later"}; nil))
p receiver.values_at(&(puts "empty"; nil))
p receiver.values_at("key")
