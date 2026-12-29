# spinel: gc-stress
# sum's block may take its element out of the Array: the parameters still
# hold it
def fill = (1..30).map { |i| "fill#{i}" * 3 }.size
def held(a) = [a, 5][0]
a = held([["one" * 9, "two" * 9], ["six" * 9, "ten" * 9]])
p(a.sum("") { |x, y| a.clear; fill; x + y })
a = held(["abc" * 9 + "d", "e" * 20])
p(a.sum("") { |x| a.clear; fill; x + "!" })
a = held([["one" * 9, "two" * 9]])
p(a.sum("") { |x, *y| a.clear; fill; x + y[0] })
