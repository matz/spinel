def f = 1
th = Thread.new { f }
p th.value
def f = 2
p f
