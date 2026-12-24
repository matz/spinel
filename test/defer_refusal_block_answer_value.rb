# spinel: defer-refusals
# A refused call deferred to run time where it is the answer of a block
# a yield reads keeps a value there: the program builds (the call raises
# NotImplementedError only where it runs).
def t(lab)
  r = yield
  puts "#{lab} #{r.inspect}"
end
t("a") { 1 }
t("c") { ObjectSpace.each_object(Class).first } if ARGV[0] == "objects"
t("s") { "x" }
