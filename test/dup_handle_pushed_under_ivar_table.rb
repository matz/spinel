# `lines << seq.dup`, seq a String built with `<<`, in a program that writes
# an instance variable by a computed name (so copies carry a builtin's ivars,
# sp_bivar_copy): the copy's handle slot was assigned the bytes the dup
# answers, and the C did not compile.
class Cfg
  def set(n, v) = instance_variable_set(n, v)
end
Cfg.new.set(:@x, 1)
lines = [+""]
seq = +""
"abc".each_char do |ch|
  seq << ch
  lines << seq.dup if ch == "b"
end
lines.last << "z"
seq << "!"
p lines, seq
