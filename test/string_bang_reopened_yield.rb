class String
  def gsub(a)
    yield "other"
  end
end
s = +"aaa"
p s.gsub("a") { |m| m + "!" }
r = s.gsub!("a") { |m| m + "!" }
p s, r.equal?(s)
