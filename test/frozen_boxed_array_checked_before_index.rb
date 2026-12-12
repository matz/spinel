# pop(n), shift(n), insert and []= on a frozen Array held boxed, or as an
# Array that may be nil: CRuby's modify check comes before the index or count
# converts, so the FrozenError comes before a nil's or a String's TypeError,
# before an object's #to_int runs, and before a negative count's
# ArgumentError. delete_at converts first, as in CRuby. A receiver that is
# not frozen converts its index as before.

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

bi = [nil, 1, [1, 2, 3].freeze][2 + ARGV.size]
t("bi pop(nil)") { bi.pop(nil) }
t("bi shift('1')") { bi.shift("1") }
t("bi pop(Idx)") { bi.pop(Idx.new) }
t("bi shift(arg)") { bi.shift(arg) }
t("bi pop(-1)") { bi.pop(-1) }
t("bi shift(-1)") { bi.shift(-1) }
t("bi pop(note(nil))") { bi.pop(note(nil)) }
t("bi insert(Idx)") { bi.insert(Idx.new) }
t("bi insert(arg, 9)") { bi.insert(arg, 9) }
t("bi insert('1', 9)") { bi.insert("1", 9) }
t("bi insert(Idx, 9, 8)") { bi.insert(Idx.new, 9, 8) }
t("bi[arg] = 9") { bi[arg] = 9 }
t("bi['1'] = 9") { bi["1"] = 9 }
t("bi[Idx] = 9") { bi[Idx.new] = 9 }
t("bi[nil, 1] = 9") { bi[nil, 1] = 9 }
t("bi[Idx, 1] = 9") { bi[Idx.new, 1] = 9 }
t("bi[arg, 1] = 9") { bi[arg, 1] = 9 }
t("bi[0, nil] = 9") { bi[0, nil] = 9 }
t("bi[0, Idx] = 9") { bi[0, Idx.new] = 9 }
t("bi delete_at(Idx)") { bi.delete_at(Idx.new) }
t("bi delete_at(10)") { bi.delete_at(10) }

bs = [nil, 1, ["a", "b", "c"].freeze][2 + ARGV.size]
t("bs pop('1')") { bs.pop("1") }
t("bs shift(Idx)") { bs.shift(Idx.new) }
t("bs insert(Idx, 'z')") { bs.insert(Idx.new, "z") }
t("bs[Idx] = 'z'") { bs[Idx.new] = "z" }
t("bs[arg, 1] = 'z'") { bs[arg, 1] = "z" }

bp = [nil, 1, [1, "b", :c].freeze][2 + ARGV.size]
t("bp pop(nil)") { bp.pop(nil) }
t("bp shift(-1)") { bp.shift(-1) }
t("bp insert(arg, 9, 8)") { bp.insert(arg, 9, 8) }
t("bp[Idx, 1] = 9") { bp[Idx.new, 1] = 9 }

an = [nil, [1, 2, 3].freeze][1 - ARGV.size]
t("an pop(Idx)") { an.pop(Idx.new) }
t("an pop(-1)") { an.pop(-1) }
t("an insert(nil, 9)") { an.insert(nil, 9) }
t("an[arg] = 9") { an[arg] = 9 }
t("an[Idx, 1] = 9") { an[Idx.new, 1] = 9 }

rows = [bi, [4, 5]]
t("rows[0][Idx, 1] = 9") { rows[0][Idx.new, 1] = 9 }

# the statement form of []=
begin
  bi[Idx.new, 1] = 9
rescue => e
  puts "bi[Idx, 1] = 9; #{e.class}"
end
begin
  bi[0, nil] = 9
rescue => e
  puts "bi[0, nil] = 9; #{e.class}"
end
begin
  bi["1"] = 9
rescue => e
  puts "bi['1'] = 9; #{e.class}"
end

# not frozen: the index converts, and its errors are as they were
b = [nil, 1, [1, 2, 3, 4, 5, 6]][2 + ARGV.size]
t("b pop(Idx)") { b.pop(Idx.new) }
t("b pop(-1)") { b.pop(-1) }
t("b shift(nil)") { b.shift(nil) }
t("b insert(Idx, 9)") { b.insert(Idx.new, 9) }
t("b[Idx, 1] = 7") { b[Idx.new, 1] = 7 }
t("b[0, Idx] = 8") { b[0, Idx.new] = 8 }
t("b[nil, 1] = 9") { b[nil, 1] = 9 }
t("b['1'] = 9") { b["1"] = 9 }
t("b[1.5, 1] = 6") { b[1.5, 1] = 6 }
b[Idx.new, 1] = 5
p b
s = [nil, 1, +"abcdef"][2 + ARGV.size]
t("s[Idx, 1] = 'X'") { s[Idx.new, 1] = "X" }
t("s[nil, 1] = 'X'") { s[nil, 1] = "X" }
t("s[/(c)/, 1] = 'Y'") { s[/(c)/, 1] = "Y" }
t("s insert(Idx, 'z')") { s.insert(Idx.new, "z") }
p s
