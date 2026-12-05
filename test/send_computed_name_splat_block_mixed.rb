# A forwarder whose send name is computed by a call, passing *a and &b,
# called once without a block and once with one.
def name_of(m) = m

def snd(o, m, *a, &b) = o.__send__(name_of(m), *a, &b)
p snd([4, 1, 3], :sort)
p snd([4, 1, 3], :map) { |x| x * 10 }
p snd([4, 1, 3], :grep, 1..3)
p snd([4, 1, 3], :grep, 1..3) { |x| x * 10 }

def snd2(o, m, *a, &b) = o.send(name_of(m), *a, &b)
p snd2([4, 1, 3], :first, 2)
p snd2([4, 1, 3], :select) { |x| x > 1 }
p snd2([4, 1, 3], :all?) { |x| x > 0 }
p snd2([4, 1, 3], :count) { |x| x > 1 }
