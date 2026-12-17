# A block whose value is a String written to a variable, read as text by
# the yield (`puts yield`, `v = yield; puts v`): the String, not its handle
def try = (puts yield)
try { x = "s" }
try { $g = "g" }
try { @x = "i" }
try { X = "c" }
try { x = "d".dup }
try { x = [1].to_s }
try { x = "s"; x }
try { x = 1 }
def try2 = (v = yield; puts v)
try2 { y = "t" }
def try3 = (p yield)
try3 { z = "p" }
