# A Rational or a Complex where a String method takes a String raises, and a
# pattern of the wrong class is named in the words of CRuby's pattern check
def t
  p yield
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
s = "abc"
t { s.split(1i) }
t { s.split(1r) }
t { s.split(1r, 1) }
t { s.partition(1r) }
t { s.partition(1) }
t { s.partition(nil) }
t { s.partition(1..2) }
t { s.partition({a: 1}) }
t { s.rpartition(1i) }
t { s.rpartition(:a) }
t { s.sub(1, "x") }
t { s.sub(1r, "x") }
t { s.gsub(1i, "x") }
t { s.gsub(2.5) { "x" } }
t { s.scan(1) }
t { s.scan(1r) }
t { s.match(1) }
t { s.match(1r) }
t { s.match?([1]) }
t { s.index(1r) }
t { s.rindex(1i) }
t { s.start_with?(1r) }
t { s.end_with?(1i) }
t { s.delete_prefix(1r) }
t { s.include?(1r) }
t { s.tr(1r, "x") }
t { s.count(1r) }
t { s + 1r }
t { s.center(9, 1r) }
t { File.join("a", 1r) }
# the arguments run first
t { s.sub((puts "pattern"; 1r), (puts "replacement"; "x")) }
# the right ones still work
t { s.partition("b") }
t { s.rpartition(/b/) }
t { s.sub("b", "x") }
t { s.scan("b") }
t { s.split("b") }
