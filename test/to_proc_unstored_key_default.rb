# `f = opts[:key]; f.to_proc` where no code names the key but the read: a
# Hash's default hands a Symbol out under it, which makes its proc.
def run(o) = (f = o[:cb]) ? f.to_proc.call("ab") : nil
h = { other: :size }
p run(h)
h.default = :reverse
p run(h)
d = Hash.new(:upcase)
d[:other] = :size
p run(d)
b = Hash.new { |_, k| k.to_s == "cb" ? :swapcase : nil }
b[:other] = :size
p run(b)
