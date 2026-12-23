# Kernel#select reached through a method added to Object that forwards its arguments, beside a class
# whose own select takes none
class Object
  def try_bang(*a, &b) = __send__(*a, &b)
end

class Tool
  def select = :tsel
end

class Bare; end

name = ->(s) { ARGV.empty? ? s : :x }

p Tool.new.try_bang(name[:select])
[
  [[[1], [], []]],
  [[[1], [], []], nil],
  [[], [], [], 0],
  [nil, nil, nil, 0],
  [[[1], [], []], nil, nil, 0],
].each do |args|
  r = (Bare.new.try_bang(name[:select], *args) rescue $!)
  p r.class
end
r = (Bare.new.try_bang(name[:select]) rescue $!)
p r.class
r = (Bare.new.try_bang(name[:select], nil, nil, nil, 0, 1) rescue $!)
p r.class
# a negative timeout, and a name only another class answers (Mutex#sleep)
r = (Bare.new.try_bang(name[:select], nil, nil, nil, -1) rescue $!)
p r
p Bare.new.try_bang(name[:sleep], 0)
p 5.try_bang(name[:sleep], 0)

# Kernel's other functions, a module receiver and a class with respond_to_missing? are as before
class R
  def respond_to_missing?(m, p = false) = true
end
p R.new.try_bang(name[:rand], 1), R.new.try_bang(name[:sleep], 0)
p R.new.try_bang(name[:select], nil, nil, nil, 0)
p Kernel.try_bang(name[:rand], 1)
p((Kernel.try_bang(name[:select]) rescue $!.class))
