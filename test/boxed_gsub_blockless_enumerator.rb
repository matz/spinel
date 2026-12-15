# gsub(pattern) and gsub!(pattern) with no block on a boxed receiver answer
# an Enumerator of the matches, as on a String; a receiver that is no
# String raises NoMethodError, and gsub! refuses a frozen String.
ROWS = [["日a", "a", 1], [3, "a", 2], [:sym, /./, 3]]
ROWS.each do |(x, t, _)|
  p((x.gsub(/./).to_a rescue $!))
  p((x.gsub(t).to_a rescue $!))
  p((x.gsub(/./).inspect rescue $!))
  p((x.gsub(/./).with_index.map { |m, i| "#{m}#{i}" } rescue $!))
  p((x.gsub("a").each { "!" } rescue $!))
  p((x.gsub!(/./).to_a rescue $!))
  y = x.dup
  p((y.gsub!(/a/).each { "Z" } rescue $!))
  p y
  p((y.gsub!(/q/).each { "Z" } rescue $!))
end
