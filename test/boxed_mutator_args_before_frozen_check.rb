# A mutator of a boxed Hash or Array (read out of a mixed Array) runs its
# arguments before it checks the receiver is frozen, as CRuby evaluates them
# before the method runs: the argument's error wins over FrozenError.
def boom = raise(ArgumentError, "arg first")
def note(x)
  puts "arg:#{x}"
  x
end
f = {a: 1}.freeze
fa = [1, 2].freeze
hs = [f, 1]
as = [fa, 1]
tries = [
  -> { hs[0].merge!(*nohs) },
  -> { hs[0].merge!(boom) },
  -> { hs[0].update(boom) },
  -> { hs[0].store(boom, 1) },
  -> { hs[0][:b] = boom },
  -> { hs[0].delete(boom) },
  -> { hs[0].replace(boom) },
  -> { hs[0].default = boom },
  -> { hs[0].merge!({b: 2}) },
  -> { hs[0].merge!(note({c: 3})) },
  -> { as[0].push(boom) },
  -> { as[0] << boom },
  -> { as[0].concat(boom) },
  -> { as[0].unshift(boom) },
  -> { as[0].insert(0, boom) },
  -> { as[0].delete(boom) },
  -> { as[0].fill(boom) },
  -> { as[0].replace(boom) },
  -> { as[0][0] = boom },
  -> { as[0].delete_at(boom) },
  -> { as[0].push(*nohs) },
  -> { as[0].push(note(4)) },
  -> { as[0].push(3) },
]
tries.each do |t|
  begin
    t.call
    p :none
  rescue NameError, ArgumentError, FrozenError => e
    p e.class
  end
end
h = {a: 1}
x = [h, 1][0]
x.merge!(*[{b: 2}], note({c: 3}))
p h
a = [1]
y = [a, {}][0]
y.push(note(2), *[3])
p a
