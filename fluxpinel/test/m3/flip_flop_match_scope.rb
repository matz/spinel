# A regexp condition keeps $~ to its method; ends of a flip-flop that are no Integer literal
def t(l) = puts("#{l}: #{(yield).inspect}")
t(12) { r = []; (1..6).each { |i| $. = i; r << i if (i == 2)..4.0 }; r }
t(16) { r = []; (1..6).each { |i| $. = i; r << i if (i == 2)..nil }; r }
t(17) { r = []; (1..6).each { |i| $. = i; r << i if (i == 2)..false }; r }
t(18) { r = []; (1..6).each { |i| $. = i; r << i if (i == 2)..true }; r }
def m; $_ = "xab"; r = (:y if !/ab/); [r, $~ && $~[0]]; end
t(20) { [m, $~] }
def m2; $_ = "xab"; :y if /a(b)/; $1; end
t(21) { "q" =~ /q/; [m2, $~[0], $1] }
def m3; $_ = "xab"; [1].each { return $~[0] if /ab/ }; end
t(22) { [m3, $~ && $~[0]] }
def m4; $_ = "xab"; (1..2).map { |i| i if (/x/)..(i == 2) }; end
t(23) { [m4, $~ && $~[0]] }
t(24) { $_ = "zz"; $~ = nil; r = (1 if /z/); [r, $~ && $~[0]] }
def m5; $_ = "xab"; :y if !/ab/; end
m5
p $~
def m6(x); $_ = "xab"; :y if /#{x}/; end
t(25) { [m6("ab"), $~] }
