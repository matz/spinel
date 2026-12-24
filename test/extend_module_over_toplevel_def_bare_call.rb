module N; def f = "N"; end
def f = "top"
p f
extend N
p f
p self.f
p method(:f).call
