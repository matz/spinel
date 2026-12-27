# An operator defined without a parameter raises ArgumentError where its
# receiver is held boxed, as it does where the class is known.
class A
  def == = true
end
class B
  def + = 1
  def < = 1
  def <=> = 1
  def === = true
  def [] = 5
end
def try
  p yield
rescue ArgumentError => e
  puts e.message
end
a = [A.new, 2]
try { A.new == 1 }
try { a.include?(1) }
try { a.index(1) }
try { a.map { |v| v == 1 } }
try { a[0] != 1 }
try { [A.new] == [3] }
try { a.include?(a[0]) }
b = [B.new, 2]
try { b.map { |v| v + 1 } }
try { b.map { |v| v < 1 } }
try { b.map { |v| v <=> 1 } }
try { b.map { |v| v === 1 } }
try { b.first[] }
try { b[1] + 1 }
