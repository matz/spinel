class CustomMatcher
  def match(re, a, b)
    [:custom, re.source, a, b, block_given? ? yield : nil]
  end
end

ch = ARGV.empty? ? "b" : "c"
p CustomMatcher.new.match(/#{ch}/, 1, 2)
p CustomMatcher.new.match(/#{ch}/, 1, 2) { :ok }

class CustomKwMatcher
  def match(re, a, kw: 1)
    [:custom, re.source, a, kw]
  end
end
xm = ARGV.empty? ? CustomKwMatcher.new : "abc"
p xm.match(/b/, 1, kw: 2)
