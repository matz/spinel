class P
  def three(a)
    yield a
  end
end
class C < P
  def three(a, &blk)
    s = :to_s.to_proc
    super(a, &s)
  end
end
p C.new.three(5) { 0 }
