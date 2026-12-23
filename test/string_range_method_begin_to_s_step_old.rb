sr = ("a".."e")
p sr.method(:begin).call
p sr.method(:to_s).call
p sr.method(:step).call(2).class
