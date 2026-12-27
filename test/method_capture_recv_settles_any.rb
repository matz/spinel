# A Method captured on a block's parameter guessed an Array (the push of a
# rescue that never runs) and then any value: the wrapper made again for
# the value it is answers as CRuby's does.
class Object
  private def hidden_mark = :root
end
class Marked
end
[Marked, String, Marked.new, 42].each do |v|
  p v.method(:hidden_mark).call
  begin; rescue StandardError; v << 0.1r; end
end
[[1], "ab", { a: 1 }].each do |v|
  p v.method(:size).call
  begin; rescue StandardError; v << 2; end
end
[[3, 1], "ba"].each do |v|
  m = v.method(:frozen?)
  p m.call
  v << "z" if v.size > 9
end
