# A Hash among the values of an Enumerator's step is a value, not the block's keywords.
PROCS = [
  proc { |x, k: 9| p [:one, x, k] },
  proc { |x, y, k: 9| p [:two, x, y, k] },
  proc { |x, y = 7, k: 9| p [:opt, x, y, k] },
  proc { |x, **o| p [:rest, x, o] },
  lambda { |x, y, k: 9| p [:lambda, x, y, k] },
]
STEPS = Enumerator.new { |y| y.yield(1, {k: 2}); y.yield(3, {k: 4}) }
held = [STEPS, [5]]
def forward(e, &b) = e.each(&b)
def forward_map(e, &b) = e.map(&b)

PROCS.each do |b|
  STEPS.each(&b)
  held[0].each(&b)
  forward(held[0], &b)
end
# (map leaves out the optional parameter)
[0, 1, 3, 4].each do |i|
  p held[0].map(&PROCS[i])
  p forward_map(held[0], &PROCS[i])
end
