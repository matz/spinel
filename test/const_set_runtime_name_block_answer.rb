# const_set of a name only the run gives, as the answer of a block a
# yield reads beside answers of other kinds: the program builds, and a
# name with no leading capital is the NameError CRuby raises.
def t(lab)
  r = yield
  puts "#{lab} #{r.inspect}"
rescue NameError => e
  puts "#{lab} #{e.class}: #{e.message}"
end
t("a") { 1 }
t("c") { Object.const_set(ARGV.fetch(0, "kq"), 1) }
t("s") { "x" }
