# A find window holds boxed elements even on a typed String array.
class Keyword
  #: (String) -> bool
  def self.===(x)
    puts x
    x == "ok"
  end
end

p(case ["ok"]; in [*, Keyword, *] then :hit; else :miss; end)
p(case ["no", "ok"]; in [*, Keyword, *] then :hit; else :miss; end)
