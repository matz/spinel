# Kernel#initialize_copy on nil, true, false, a number or a Symbol, sent by
# name to a value read out of an Array or to one typed so: the value is
# frozen, so it raises FrozenError naming it, but given the value itself
# it answers the value.
def try
  p yield
rescue FrozenError => e
  p [e.class, e.message, e.receiver]
end

try { [nil, 1][0].send(:initialize_copy, 2) }
try { [nil, 1][1].send(:initialize_copy, 2) }
try { [true, 1][0].send(:initialize_copy, false) }
try { [:a, 1][0].send(:initialize_copy, :b) }
try { [1.5, 1][0].send(:initialize_copy, 2.5) }
try { [nil, 1][0].send(:initialize_copy, nil) }
try { [nil, 7][1].send(:initialize_copy, 7) }
try { nil.send(:initialize_copy, 2) }
try { 1.send(:initialize_copy, 2) }
try { :a.send(:initialize_copy, :b) }
try { 2.5.send(:initialize_copy, 1.5) }
try { false.send(:initialize_copy, true) }
try { 3.send(:initialize_copy, 3) }
try { x = 4; x.send(:initialize_copy, 5) }
try { y = :s; y.send(:initialize_copy, :s) }
begin
  1.initialize_copy(2)
rescue NoMethodError => e
  p e.class
end
try { [nil, 1][0].send(:initialize_dup, 2) }
try { [nil, 1][1].send(:initialize_clone, 3) }
