# Complex(s, exception: false) reads a String softly through a flag that is
# each thread's own, so a strict Complex(s) on another thread still raises
s = "zz"
stop = false
t = Thread.new { n = 0; until stop; Complex(s, exception: false); n += 1; end; n }
bad = 0
20000.times do
  begin
    Complex(s)
    bad += 1
  rescue ArgumentError
  end
end
stop = true
t.join
p bad
