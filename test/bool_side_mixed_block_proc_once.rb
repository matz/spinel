$n = 0

class Callable
  def to_proc
    $n += 1
    proc { |x| x * 10 }
  end
end

def mk_cb
  $n += 1
  proc { |x| x * 10 }
end

class TrueClass
  def mix(&b) = b ? :got : :none
end

class FalseClass
  def mix = yield(2)
end

def run_call(b)
  $n = 0
  r = b.mix(&mk_cb)
  [r, $n]
end

def run_conv(b, c)
  $n = 0
  r = b.mix(&c)
  [r, $n]
end

p run_call(false)
p run_call(true)
p run_conv(false, [Callable.new, nil].first)
p run_conv(true, [Callable.new, nil].first)
