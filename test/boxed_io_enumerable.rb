# Enumerable calls on an IO read back out of an Array walk its lines
def pipe_io(text)
  r, w = IO.pipe
  w.write text
  w.close
  [r, 1][0]
end

def t(label)
  print label, ": "
  p yield
rescue IOError => e
  puts "IOError #{e.message}"
end

text = "ab\ncd\nef\n"
t("count") { pipe_io(text).count }
t("count(x)") { pipe_io(text).count("cd\n") }
t("count {}") { pipe_io(text).count { |l| l.start_with?("c") } }
t("include?") { pipe_io(text).include?("ef\n") }
t("member?") { pipe_io(text).member?("zz\n") }
t("sum") { pipe_io(text).sum("") }
t("first(2)") { pipe_io(text).first(2) }
t("find") { pipe_io(text).find { |l| l.start_with?("c") } }
t("each_with_index") { a = []; pipe_io(text).each_with_index { |l, i| a << [l, i] }; a }
t("drop_while") { pipe_io(text).drop_while { |l| l.start_with?("a") } }
t("take_while") { pipe_io(text).take_while { |l| l.start_with?("a") } }
t("inject") { pipe_io("a\nbb\nccc\ndddd\n").inject { |a, b| a + b } }
t("reduce") { pipe_io("a\nbb\nccc\n").reduce { |a, b| a + b.size.to_s } }
t("partition") { pipe_io(text).partition { |l| l.start_with?("a") } }
t("group_by") { pipe_io(text).group_by(&:size) }
t("min_by") { pipe_io(text).min_by { |l| l } }
t("minmax_by") { pipe_io(text).minmax_by { |l| l } }
t("flat_map") { pipe_io(text).flat_map { |l| [l.chomp] } }
t("filter_map") { pipe_io(text).filter_map { |l| l.chomp if l.start_with?("c") } }
t("each") { a = []; pipe_io(text).each { |l| a << l }; a }
t("each_entry") { a = []; pipe_io(text).each_entry { |l| a << l }; a }
t("reverse_each") { a = []; pipe_io(text).reverse_each { |l| a << l }; a }
t("each_entry.to_a") { pipe_io(text).each_entry.to_a }
t("reverse_each.to_a") { pipe_io(text).reverse_each.to_a }

# the block walks return the IO; a block passed with & runs the same way
t("each_with_index returns") { pipe_io(text).each_with_index { |l, i| }.class }
t("reverse_each returns") { pipe_io(text).reverse_each { |l| }.class }
t("each_entry returns") { pipe_io(text).each_entry { |l| }.class }
t("reverse_each(&proc) returns") { pipe_io(text).reverse_each(&proc { |l| l.chomp }).class }
t("map(&proc)") { pipe_io(text).map(&proc { |l| l.chomp }) }

# a Proc held in a local and passed with & (sp_poly_enum_proc)
pr = proc { |l| l.chomp }
x = pipe_io(text)
print "reverse_each(&pr) returns: "
p x.reverse_each(&pr).class
x = pipe_io(text)
print "map(&pr): "
p x.map(&pr)

# first, first(n), include? and find stop reading at their result
x = pipe_io(text); t("first, then gets") { [x.first, x.gets] }
x = pipe_io(text); t("first(1), then gets") { [x.first(1), x.gets] }
x = pipe_io(text); t("include?, then gets") { [x.include?("ab\n"), x.gets] }
x = pipe_io(text); t("find, then gets") { [x.find { |l| l == "ab\n" }, x.gets] }
x = pipe_io(text); t("count, then gets") { [x.count, x.gets] }
x = pipe_io(text)
t("sum(0) raises at the first line, then gets") do
  begin
    x.sum(0)
  rescue TypeError => e
    [e.message, x.gets]
  end
end
x = pipe_io(text)
t("sum raises at the first line, then gets") do
  begin
    x.sum
  rescue TypeError => e
    [e.message, x.gets]
  end
end
t("sum of an empty IO") { pipe_io("").sum }

# a writer that stays open: these read nothing, or one line, before EOF
r, w = IO.pipe
w.puts "a"
w.flush
x = [r, 1][0]
t("each_entry Enumerator, then next") { x.each_entry.next }
t("reverse_each Enumerator") { x.reverse_each.class }
t("each_with_index Enumerator") { x.each_with_index.class }
w.puts "c"
w.flush
stop = proc { |l| raise "stop #{l.chomp}" }
begin
  x.map(&stop)
rescue RuntimeError => e
  puts "map(&stop) raises at the first line: #{e.message}"
end
w.puts "d"
w.flush
begin
  x.count(&stop)
rescue RuntimeError => e
  puts "count(&stop) raises at the first line: #{e.message}"
end
t("map raises at the first line") do
  w.puts "b"
  w.flush
  begin
    x.map { |l| raise "stop #{l.chomp}" }
  rescue RuntimeError => e
    e.message
  end
end
w.close

r, w = IO.pipe
wb = [w, 1][0]
t("count on a write end") { wb.count }
w.close
rb = [r, 1][0]
rb.close
t("count on a closed IO") { rb.count }
