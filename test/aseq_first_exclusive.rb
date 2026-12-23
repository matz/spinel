# first of an arithmetic sequence whose exclusive end is behind the begin is
# nil, as with an inclusive end behind it; an end equal to the begin is not behind.
p((5...1).step(1).first, (1...5).step(-1).first, (5...5).step(1).first, (5...5).step(-1).first)
p((5.0...1.0).step(1.0).first, (1.0...5.0).step(-1.0).first, (5.0...5.0).step(1.0).first)
p((5..1).step(1).first, (5..5).step(1).first, (5..5).step(-1).first)
p((1...5).step(1).first, (5...1).step(-1).first, (1.0...5.0).step(0.5).first)
p 5.step(1, 1).first, 1.step(5, -1).first, 5.step(5, 1).first
def first_of(range, step) = range.step(step).first
p first_of(5...1, 1), first_of(1...5, -1), first_of(1...5, 1), first_of(3.0...3.0, 1.0)
