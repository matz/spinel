# gsub with a block raises when the block changes the receiver, and sub!/gsub! refuse a frozen one before the block
def t
  p yield
rescue RuntimeError, FrozenError => e
  puts e.message
end
t { s = +"abcb"; s.gsub("b") { s << "x"; "y" } }
t { s = +"abcb"; s.gsub(/b/) { s << "x"; "y" } }
t { s = +"abcb"; s.gsub("b") { s.clear; "y" } }
t { s = +"abcb"; a = s; s.gsub("b") { a << "x"; "y" } }
t { @i = +"abcb"; @i.gsub("b") { @i << "x"; "y" } }
t { x = [+"abcb", 1][0]; x.gsub("b") { x << "x"; "y" } }
t { x = [+"abcb", 1][0]; x.sub!("b") { x << "x"; "y" } }
t { x = [+"abcb", 1][0]; x.gsub!(/b/) { x << "x"; "y" } }
t { s = +"abcb"; s.sub("b") { s << "x"; "y" } }
# a block that leaves the receiver alone
t { s = +"abcb"; o = +""; r = s.gsub("b") { o << "."; "y" }; [r, o] }
t { x = [+"abcb", 1][0]; [x.gsub("b") { "y" }, x.sub!("b") { "z" }, x] }
# frozen receivers
t { f = "abcb".dup.freeze; f.sub!("b") { puts "ran"; "y" } }
t { f = "abcb".dup.freeze; f.sub!(/b/) { puts "ran"; "y" } }
t { f = "abcb".dup.freeze; f.gsub!("b") { puts "ran"; "y" } }
t { f = "abcb".dup.freeze; f.sub!("z") { puts "ran"; "y" } }
t { f = ["abcb".dup.freeze, 1][0]; f.sub!("b") { puts "ran"; "y" } }
t { f = ["abcb".dup.freeze, 1][0]; f.sub!(/b/) { puts "ran"; "y" } }
t { @f = "abcb".dup.freeze; @f.sub!("b") { puts "ran"; "y" } }
t { f = "abcb".dup.freeze; [f.gsub("b") { "y" }, f.sub("b") { "y" }] }
# an edit that keeps the length and the buffer raises nothing
t { s = +"abcb"; [s.gsub("b") { s.replace(s.dup); "y" }, s] }
t { s = +"abcb"; [s.gsub("b") { s.replace(s); "y" }, s] }
t { s = [+"abcb", 1][ARGV.size]; [s.gsub("b") { s[0] = "a"; "y" }, s] }
t { @j = +"abcb"; [@j.gsub(/b/) { @j.replace(@j.dup); "y" }, @j] }
t { s = +"abcb"; a = s; [s.gsub("b") { a << ""; "y" }, s] }
t { x = [+"abcb", 1][0]; [x.sub!("b") { x.replace(x.dup); "y" }, x] }
