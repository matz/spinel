# \` and \' in the replacement of a String pattern: the text before and after each match
p "hello!".gsub("l", '<\`>'), "hello!".gsub("l", "<\\'>")
p "hello!".sub("l", '<\`|\0|\&|\\\\|\1>'), "hello!".sub("", "<\\'>"), "hello!".sub("", '<\`>')
p "hello!".gsub("", '<\`>'), "hello!".gsub("", "<\\'>")
p "héé".gsub("", '<\`>'), "héé".gsub("é", "<\\'>"), "".gsub("", '<\`>')
p "hello!".gsub("z", '<\`>'), "hello!".sub("z", "<\\'>")
p "hello!".gsub("l", '\\\\`'), "hello!".gsub("l", '\x\`')
s = +"hello!"
p s.sub!("h", "<\\'>"), s
s = +"hello!"
p s.gsub!("l", '<\`>'), s, s.gsub!("z", '\`')
"hello!".gsub("l", '\`')
p $~[0], $~.begin(0), $~.pre_match
"hello!".gsub("z", '\`')
p $~
x = [1, "hello!"][1]
p x.gsub("l", '<\`>'), x.sub("l", "<\\'>")
p "a\0b\0c".gsub("\0", '<\`>')
# (a String pattern has no groups to name)
['\k<x>', '[\k<0>]', '\`\k<x>', '\k<x', '\kx', '\\\\k<x>'].each do |r|
  p "hello".gsub("l", r)
  p "hello".sub("l", r)
rescue IndexError, RuntimeError => e
  puts "#{e.class}: #{e.message}"
end
p "hello".gsub("z", '\k<x>'), "hello".sub("z", '\`\k<x>')
# (an empty pattern matches between the bytes of a binary String)
p "\xC3\xA9".b.gsub("", "-"), "\xC3\xA9".b.gsub("", '<\`>'), "\u00e9a".gsub("", "-"), "\u00e9a".gsub("", '<\`>')
