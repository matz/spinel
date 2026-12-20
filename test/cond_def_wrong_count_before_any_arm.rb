# A method defined under a condition that has not run is no method: a
# call with a count its def would refuse raises NoMethodError, not an
# ArgumentError, and does not answer a value.
$c = ARGV.size > 5
$d = ARGV.size < 5
class A
  def m = 1 if $c
  def n(a, b = 2) = a + b if $c
  def k(a) = a if $d
end
def try
  p yield
rescue NoMethodError => e
  puts "NoMethodError #{e.message}"
rescue ArgumentError => e
  puts "ArgumentError #{e.message}"
end
try { A.new.m(1) }
try { A.new.n }
try { A.new.n(1, 2, 3) }
try { A.new.k }
try { A.new.k(1, 2) }
try { A.new.k(4) }
