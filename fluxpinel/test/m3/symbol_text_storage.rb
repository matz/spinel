# short names, long ones, one with a NUL, one in another encoding
names = (0...400).map { |i| "name_#{i}_#{"x" * (i % 7)}" } +
        ["", "a", "ü", "n\0l", "\0", "n\0m", "x" * 1100, "x" * 1101, "y" * 40_000, "日本", "with space", "a=", "[]"]
syms = names.map(&:to_sym)
3.times { GC.start }
p syms.each_with_index.all? { |s, i| s.to_s == names[i] && s.name == names[i] && s.size == names[i].size }
p syms.each_with_index.all? { |s, i| names[i].dup.to_sym.equal?(s) }
p syms.last(13).map(&:size), "ü".to_sym.encoding
p syms.uniq.size, syms.sort.first(3), syms[-13].inspect, syms[-10] == "n\0l".to_sym, syms[-10] == :n

# a name is frozen and one object
s = :some_name
p s.name.frozen?, s.name.equal?(s.name), "#{s}!", s.to_s + "?", s.name

# methods, variables and constants made from names at run time
class Made
  120.times { |i| define_method("m#{i}") { i }; const_set("C#{i}", i); class_variable_set("@@v#{i}", i) }
end
o = Made.new
120.times { |i| o.instance_variable_set("@i#{i}", i) }
GC.start
p (0...120).sum { |i| o.send("m#{i}") + Made.const_get("C#{i}") + Made.class_variable_get("@@v#{i}") + o.instance_variable_get("@i#{i}") }
p Made.instance_methods(false).size, o.instance_variables.last, Made.constants.size
p o.respond_to?(:m119), o.respond_to?("m1190"), (o.m1190 rescue $!.name)

# threads that intern the same names at once
p 4.times.map { Thread.new { (0...500).map { |i| "shared_#{i}".to_sym } } }.map(&:value).uniq.size
