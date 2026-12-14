# A Hash's keep_if / delete_if as the value of a yielded block answers the
# Hash: the block's statement form was the filter loop alone, with no value.
def show = p(yield)
def twice = [yield, yield]

h = {b: 2, a: 1, c: 3}
show { h.keep_if { |k, v| v != 1 } }
show { h.delete_if { |k, v| v == 3 } }
g = {"x" => 1, "y" => 2}
show { g.keep_if { |k, v| v > 1 } }
i = {1 => 1.5, 2 => 2.5}
show { i.delete_if { |k, v| v < 2 } }
m = {a: 1, b: nil}
show { m.reject! { |k, v| v.nil? } }
show { m.select! { |k, v| true } }
p(twice { h.keep_if { |k, v| true } })
x = show { h.delete_if { |k, v| false }; h.keep_if { |k, v| true } }
p x
