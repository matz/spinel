class Doc < String
  def upcase_all(re)
    gsub!(re) { $&.upcase }
    self
  end

  def swap
    if self =~ /b+/
      gsub!($&) { "<#{$&}>" }
    end
    self
  end
end
puts Doc.new("abba").upcase_all(/b/), Doc.new("abba").swap
[Doc.new("xbbx"), "ybby"].each { |t| t = t.dup; t =~ /b+/; r = $&; t.gsub!(r) { "-" }; puts t }

class Doc
  def same(pattern)
    gsub!(pattern) { |part| "abc".dup.sub!("z", "x"); part }
  end
end
p Doc.new("abba").same(/b/), Doc.new("abba").same(/z/)
