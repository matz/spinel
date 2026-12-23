# a rest, an optional or a trailing parameter of a block that a String's walk,
# a scan, a fetch, a then or a File gives one value
"ab".scan(/./) { |*a| p a }
"ab".scan("a") { |a, *b| p [a, b] }
"abab".scan(/(a)(b)/) { |*a| p a }
"abab".scan(/(a)(b)/) { |a, *b| p [a, b, $~[0]] }
"abab".scan(/(a)(b)/) { |a, *| p a }
"a".scan(/(a)(b)?/) { |a, b = 7, *c| p [a, b, c] }
"ab".scan(/./) { |a, k: 3, **o| p [a, k, o] }
"ab".each_codepoint { |*a, b| p [a, b] }
"ab".chars { |a, b = 5| p [a, b] }
"a\nb".lines { |a, *b| p [a, b] }
"a\nb".each_line(chomp: true) { |*a| p a }
"a,b".split(",") { |*a| p a }
p "ab".gsub(/./) { |*a, b| (a << b).inspect }, "ab".sub("a") { |a, b = "z"| a + b }

p [1].fetch(9) { |*a| a }, [1].fetch(9) { |a, *b| [a, b] }, {a: 1}.fetch(:z) { |a, b = 2| [a, b] }
p [1].delete(9) { |*a| a }, {a: 1}.delete(:z) { |a, *b| [a, b] }
p 5.then { |a, *b| [a, b] }, [1, 2].then { |a, *b| [a, b] }
5.tap { |a, *b| p [a, b] }

path = "tmp_block_rest_one_value.txt"
File.write(path, "l1\nl2\n")
File.foreach(path) { |*a| p a }
File.open(path) { |f, *r| f.each_line { |a, *b| p [a, b] }; p r }
File.open(path) { |f| f.each_byte { |*a| p a; break } }
File.delete(path)

# the same on a receiver of more than one class
["ab", [1, 2, 3], {a: 1}, "b".."c"].each do |x|
  case x
  when Array
    x.each_slice(2) { |a, *b| p [a, b] }
    p x.fetch(9) { |*a| a }
  when Hash
    p x.transform_values { |a, *b| [a, b] }, x.transform_keys { |*a| a }
  when String
    x.each_char { |*a| p a }
    x.each_byte { |a, *b| p [a, b] }
    x.upto("ac") { |a, b = 5, *c| p [a, b, c] }
    x.scan(/(.)(.)/) { |a, *b| p [a, b] }
  end
end
[[[1, 2], [3, 4]], {a: 1}].each { |x| x.each { |a, *| p a } }
[7, "ab"].each { |x| p x.then { |a, *b| [a, b] } }

# the parameters are the block's own, a fresh one each step
a = :outer
kept = []
"ab".scan(/./) { |*a| kept << -> { a } }
p a, kept.map(&:call)
