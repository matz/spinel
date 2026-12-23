# strip!, lstrip! and rstrip! with selector arguments and a block: the block
# is unused, as CRuby ignores it, and the receiver is changed in place.

s = +"xxabxx"
p [s.strip!("x") { 1 }, s]
s = +"xxabxx"
p [s.lstrip!("x") { 1 }, s]
s = +"xxabxx"
p [s.rstrip!("x") { 1 }, s]
s = +"ab"
p [s.strip!("x") { 1 }, s]
s = +"xyabyx"
p [s.strip!("x", "y") { 2 }, s]
s = +" ab "
p [s.strip! { 1 }, s]
p "xxabxx".strip("x") { 1 }
p "xxabxx".lstrip("x") { 1 }

# a singleton method of the plain name does not change the bang's result
s = +" x "
def s.strip = "override"
p [s.strip! { 1 }, s]
s = +" x "
def s.strip = "override"
p [s.strip!, s]
s = +"x"
def s.upcase = "override"
p [s.upcase! { 1 }, s]
