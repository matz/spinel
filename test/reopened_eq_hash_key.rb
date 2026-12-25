# spinel: gc-stress
# Hash#key asks the program's == of the values.
class Integer; def ==(o) = o.to_s.eql?(to_s); end
$h = { "a" => 1, "b" => 2 }
p $h.key(2), $h.key("1"), $h.key(9), $h.value?("2"), { 1.5 => "x" }.key("x"), { a: "x" }.key("x"), { 1 => :a }.key(:a), {}.key(1)
p({ "a" => 1.5 }.key(1.5), { [1] => 2 }.key(2), { nil => 3 }.key(3), { a: 1, b: nil }.key("1"), { "z" => 1 }.key(1)&.upcase)
def f(h) = h&.key(1)
p f(nil), f({ "q" => 1 })
