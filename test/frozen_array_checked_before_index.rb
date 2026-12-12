# pop(n), shift(n), insert, slice! and []= on a frozen Array: CRuby's
# modify check comes before the index or count converts, so the FrozenError
# comes before a nil's or a String's TypeError, before an object's #to_int
# runs, and before a negative count's ArgumentError or a too small index's
# IndexError. The argument still runs first. An Array that is not frozen
# converts its index as before.

class Idx
  def to_int
    puts "to_int"
    1
  end
end

def arg = [nil, 1][ARGV.size]
def note(x)
  puts "arg"
  x
end

def t(label)
  print label, " => "
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

ai = [1, 2, 3].freeze
t("ai pop(nil)") { ai.pop(nil) }
t("ai shift('1')") { ai.shift("1") }
t("ai pop(Idx)") { ai.pop(Idx.new) }
t("ai shift(arg)") { ai.shift(arg) }
t("ai pop(-1)") { ai.pop(-1) }
t("ai shift(-1)") { ai.shift(-1) }
t("ai pop(note(nil))") { ai.pop(note(nil)) }
t("ai insert(Idx)") { ai.insert(Idx.new) }
t("ai insert(arg, 9)") { ai.insert(arg, 9) }
t("ai insert(Idx, 9, 8)") { ai.insert(Idx.new, 9, 8) }
t("ai insert(-10, 9)") { ai.insert(-10, 9) }
t("ai insert(-10, 9, 8)") { ai.insert(-10, 9, 8) }
t("ai slice!(nil)") { ai.slice!(nil) }
t("ai slice!(Idx, 1)") { ai.slice!(Idx.new, 1) }
t("ai slice!(0, nil)") { ai.slice!(0, nil) }
t("ai[arg] = 9") { ai[arg] = 9 }
t("ai[Idx, 1] = 9") { ai[Idx.new, 1] = 9 }
t("ai[0, arg] = 9") { ai[0, arg] = 9 }

as = ["a", "b", "c"].freeze
t("as pop('1')") { as.pop("1") }
t("as shift(Idx)") { as.shift(Idx.new) }
t("as insert(Idx, 'z')") { as.insert(Idx.new, "z") }
t("as insert(-10, 'z')") { as.insert(-10, "z") }
t("as slice!(arg)") { as.slice!(arg) }
t("as[Idx] = 'z'") { as[Idx.new] = "z" }

af = [1.5, 2.5].freeze
t("af pop(nil)") { af.pop(nil) }
t("af insert(arg, 9.5)") { af.insert(arg, 9.5) }
t("af slice!(Idx)") { af.slice!(Idx.new) }

ap = [1, "b", :c].freeze
t("ap pop(nil)") { ap.pop(nil) }
t("ap shift(-1)") { ap.shift(-1) }
t("ap insert(Idx, 9)") { ap.insert(Idx.new, 9) }
t("ap insert(arg, 9, 8)") { ap.insert(arg, 9, 8) }
t("ap insert(-10, 9, 8)") { ap.insert(-10, 9, 8) }
t("ap slice!('1')") { ap.slice!("1") }
t("ap slice!(arg, 1)") { ap.slice!(arg, 1) }
t("ap[Idx, 1] = 9") { ap[Idx.new, 1] = 9 }

# the statement form of []=
begin
  ai[arg] = 9
rescue => e
  puts "ai[arg] = 9; #{e.class}"
end
begin
  as[Idx.new] = "z"
rescue => e
  puts "as[Idx] = 'z'; #{e.class}"
end
begin
  ai[arg, 1] = 9
rescue => e
  puts "ai[arg, 1] = 9; #{e.class}"
end

# not frozen: the index converts, and its errors are as they were
b = [1, 2, 3, 4, 5, 6]
t("b pop(1.9)") { b.pop(1.9) }
t("b shift(Idx)") { b.shift(Idx.new) }
t("b pop(nil)") { b.pop(nil) }
t("b pop(-1)") { b.pop(-1) }
t("b insert(Idx, 9)") { b.insert(Idx.new, 9) }
t("b insert(-10, 9)") { b.insert(-10, 9) }
t("b slice!(Idx, 1)") { b.slice!(Idx.new, 1) }
t("b[Idx] = 7") { b[Idx.new] = 7 }
t("b[1.0, 1] = 8") { b[1.0, 1] = 8 }
b[Idx.new] = 5
p b
s = ["a", "b", "c"]
t("s insert(Idx, 'z')") { s.insert(Idx.new, "z") }
s[Idx.new, 1] = "y"
p s
