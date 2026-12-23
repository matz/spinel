# A Struct's yielding method whose `&b` only a block run in place reads,
# with an override in a class below: a call on the Struct runs the method
# through the class dispatch, which calls its proc form; the clone is written
# though the method's own b is no cell
S = Struct.new(:x) do
  def run(n, &b)
    yield n
    [1].each { b.call(x + n) }
    :s
  end
end
class T < S
  def run(n)
    yield n * 2
    :t
  end
end
s = S.new(9)
p s.run(1) { |v| p v }
p T.new(3).run(4) { |v| p v }
