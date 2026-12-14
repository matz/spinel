# spinel: gc-stress
class IO
  def probe(a = yield(3))
    yield a
  end
end

def outer
  p STDOUT.probe { |n| n + 1 }
  p STDOUT.probe(yield(2)) { |n| n * 2 }
  begin
    STDOUT.probe
  rescue LocalJumpError
    p :no_block
  end
  p yield(5)
end

outer { |n| n + 10 }
