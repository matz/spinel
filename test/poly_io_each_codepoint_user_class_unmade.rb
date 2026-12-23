# each_codepoint on a boxed value that may be an IO or a String, where a
# class no value here can be (never instantiated) defines the name: the
# IO's stream Enumerator and the String's codepoints.
class P1
  def each_codepoint = nil
end
r, w = IO.pipe
w.close
[r, "abc"].each { |x| p x.each_codepoint.map { |c| c + 1 } }
r2, w2 = IO.pipe
w2.write("hi"); w2.close
[r2, "x"].each { |x| p x.each_codepoint.to_a }
