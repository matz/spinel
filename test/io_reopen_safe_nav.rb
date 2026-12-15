# spinel: gc-stress
class IO
  def probe(n)
    p :called
    yield n
  end
end
def check(io = nil)
  p io&.probe((p :arg; 3)) { |n| n + 1 }
  p io&.probe(2) { |n| break n + 3 }
end
check
check(STDOUT)
