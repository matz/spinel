class P
  def each2(a, &b); [a, a + 1].map(&b); end
end
class C < P
  def each2(a, s)
    s = :to_s if s.nil?
    super(a, &s)
  end
end
p C.new.each2(3, :succ)
p C.new.each2(3, nil)
