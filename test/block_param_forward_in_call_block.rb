# A method's block parameter, anonymous or named, handed on with `&`
# from inside a block given to `.call` on a parameter: the block is a
# proc there, so the parameter is kept as one.
class T
  def initialize(cbs) = @cbs = cbs
  def before(index = 0, &)
    cb = @cbs[index]
    if cb
      cb.call(self) { after(index + 1, &) }
      yield
    end
  end
  def after(index = 0, &b)
    p [:after, index, b.call]
  end
end
p T.new([]).before { :skip }
p T.new([->(t, &k) { k.call }]).before { :run }

class U
  def initialize(cbs) = @cbs = cbs
  def before(index = 0, &blk)
    cb = @cbs[index]
    if cb
      cb.call(self) { after(index + 1, &blk) }
      yield
    end
  end
  def after(index = 0, &b)
    p [:after, index, b.call]
  end
end
p U.new([->(t, &k) { k.call }]).before { :named }

def after2(&b) = b.call
def before2(cb, &blk)
  r = cb.call { after2(&blk) }
  yield
  r
end
p before2(proc { |&k| k.call }) { :proc_form }
