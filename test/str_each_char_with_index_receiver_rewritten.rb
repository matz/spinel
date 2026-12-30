s = +"abc"
r = s.each_char.with_index { |ch, i| s = "x" if i == 0 }
p r, s
t = +"a b"
u = t.each_char.with_index { |ch, i| t << "!" if i == 0 }
p u, t
@v = "xy"
w = @v.each_char.with_index(1) { |ch, i| @v = ch * i }
p w, @v
# the offset writes it, or is nil
a = "abc"
b = a.each_char.with_index((a = "x"; 1)) { |ch, i| print ch, i, " " }
puts
p b, a
c = "ab"
d = c.each_char.with_index(nil) { |ch, i| c = "x" if i == 0; print ch, i, " " }
puts
p d, c
# a File's lines, whose walk answers the File
def lines(io)
  r = io.each_line.with_index(1) { |l, n| io = nil if n > 99; puts "#{n}: #{l}" }
  p r.class
end
path = "tmp_str_each_line_with_index.txt"
File.write(path, "one\ntwo\n")
lines(File.open(path))
File.delete(path)
