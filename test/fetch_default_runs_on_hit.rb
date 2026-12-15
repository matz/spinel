# fetch's default is an argument: CRuby evaluates it on a hit too, after
# the receiver and the key.
$t = []
h = { a: 1 }
p h.fetch(:a, ($t << 1; 9)), $t
$t = []
p [10, 20].fetch(0, ($t << 2; 5)), $t
$t = []
p h.fetch(:a, ($t << 3; 1)) + ($t << 4; 1), $t
$t = []
p h.fetch(:z, ($t << 5; 7)), $t
$t = []
p h.fetch(($t << 6; :a), ($t << 7; 0)), $t
def key_of(x) = ($t << x; :a)
$t = []
p h.fetch(key_of(8), key_of(9)), $t
# a default that can only raise, or that answers nil, runs on a hit too
x = 0
begin
  p h.fetch(:a, 1 / x)
rescue ZeroDivisionError
  p :raised
end
begin
  p({ 1 => 2 }.fetch(1, 10 % x))
rescue ZeroDivisionError
  p :raised
end
begin
  p [10, 20].fetch(0, 1 / x)
rescue ZeroDivisionError
  p :raised
end
p({ 1 => 2 }.fetch(1, puts("ran")))
p({ "k" => "v" }.fetch("k", puts("ran")))
