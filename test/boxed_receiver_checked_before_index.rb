# pop(n), shift(n), delete_at(i) and insert(i, ...) on a boxed receiver that
# has no such method: CRuby's NoMethodError (or Hash#shift's and
# String#insert's ArgumentError) comes before the index converts, and a
# count of 0 is no Array. An Array receiver still converts its index.

class Idx
  def to_int
    puts "to_int"
    1
  end
end

def recv(i) = [nil, { a: 1 }, "abc", 5, :s, [1, 2, 3]][i]
def opt = [nil, [1, 2]][ARGV.size]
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

5.times do |i|
  t("#{i} pop(nil)") { recv(i).pop(nil) }
  t("#{i} pop(0)") { recv(i).pop(0) }
  t("#{i} pop(-1)") { recv(i).pop(-1) }
  t("#{i} shift(nil)") { recv(i).shift(nil) }
  t("#{i} shift(0)") { recv(i).shift(0) }
  t("#{i} pop(arg)") { recv(i).pop(arg) }
  t("#{i} pop(1.5)") { recv(i).pop(1.5) }
  t("#{i} delete_at(nil)") { recv(i).delete_at(nil) }
  t("#{i} insert(nil, 1)") { recv(i).insert(nil, 1) }
  t("#{i} insert(nil, 1, 2)") { recv(i).insert(nil, 1, 2) }
  t("#{i} insert(nil)") { recv(i).insert(nil) }
end

t("opt pop(nil)") { opt.pop(nil) }
t("opt shift(0)") { opt.shift(0) }
t("opt delete_at(nil)") { opt.delete_at(nil) }

# the argument is still evaluated first, and an object's #to_int is not run
t("nil pop(note)") { recv(0).pop(note(Idx.new)) }
t("nil delete_at(Idx)") { recv(0).delete_at(Idx.new) }
t("nil insert(Idx, 1)") { recv(0).insert(Idx.new, 1) }

# a block the call does not use changes none of this
t("nil pop(nil) {}") { recv(0).pop(nil) { } }
t("opt delete_at(nil) {}") { opt.delete_at(nil) { } }
t("nil insert(nil, 1) {}") { recv(0).insert(nil, 1) { } }

# an Array converts its index as before
t("ary pop(nil)") { recv(5).pop(nil) }
t("ary pop(1.9)") { recv(5).pop(1.9) }
t("ary shift(Idx)") { recv(5).shift(Idx.new) }
t("ary delete_at(1.0)") { recv(5).delete_at(1.0) }
t("ary insert(Idx, 9)") { recv(5).insert(Idx.new, 9) }
t("ary insert(1.0, 7, 8)") { recv(5).insert(1.0, 7, 8) }
t("ary insert(nil)") { recv(5).insert(nil) }
t("ary") { recv(5) }
