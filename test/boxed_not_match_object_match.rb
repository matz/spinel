# !~ on a boxed value where Object defines =~: it is that =~ negated, but for a value whose own
# class has one.
def nm(s) = s + ""
def t(l)
  r = yield
  puts "#{l} #{r.inspect}"
rescue NotImplementedError, StandardError => e
  puts "#{l} #{e.class}: #{e.message}"
end
class Object; def =~(o) = :mine; end
[[1, 2], {a: 1}, "ab", 3, :s, nil, 1..2, 2.5].each { |v| t("b") { v =~ /a/ } }
[[1, 2], {a: 1}, "ab", 3, :s, nil, 1..2, 2.5].each { |v| t("n") { v !~ /a/ } }
