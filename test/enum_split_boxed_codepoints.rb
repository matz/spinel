# A block form of map and its kin on the codepoints of a boxed value, beside a
# class with an #each of its own, where the program makes an IO
class Box
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
p Box.new.map { |x| x + 1 }

def io(s)
  r, w = IO.pipe
  w << s
  w.close
  r
end

[io("abc"), "abc", "é"].each do |x|
  p x.each_codepoint.map { |c| c + 1 }
end
[io("abc"), "abc"].each { |x| p x.each_codepoint.select { |c| c.odd? } }
[io("abc"), "abc"].each { |x| p x.each_codepoint.reject { |c| c.odd? } }
[io("abc"), "abc"].each { |x| p x.each_codepoint.inject { |a, c| a + c } }
[io("abc"), "abc"].each { |x| p x.each_codepoint.sort_by { |c| -c } }
[io("abc"), "abc"].each { |x| x.each_codepoint.each_slice(2) { |s| p s } }
[io("abc"), "abc"].each { |x| p x.each_codepoint.to_h { |c| [c, c.chr] } }

# the class's own walk through the same kind of box
[Box.new, [3, 4]].each { |x| p x.map { |c| c + 1 } }

begin
  [io("abc"), 1][1].each_codepoint.map { |c| c }
rescue NoMethodError => e
  puts e.message
end
