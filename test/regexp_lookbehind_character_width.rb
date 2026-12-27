# A look-behind steps back by characters, so branches of one character are one
# width whatever bytes they take. Where the alternation was not the whole body,
# or stood in a capture, branches of the same length in characters and another
# in bytes were refused: "invalid pattern in look-behind".
def show(src, *texts)
  r = Regexp.new(src)
  puts "#{src} #{texts.map { |t| t =~ r }.inspect}"
rescue RegexpError
  puts "#{src} refused"
end

texts = ["раг", "*аг", "р*г", "**г", "xаг", "г", "аг"]
show('(?<!(?:р|\*)а)г', *texts)
show('(?<!(?:р|\*)(?:а|\*))г', *texts)
show('(?<=(?:р|\*)(?:а|\*))г', *texts)
show('(?<=(р|\*))г', *texts)
show('(?<!(?:р|(?:x|\*))а)г', *texts)
show('(?<=(?:日|é|a)b)c', "日bc", "ébc", "abc", "xbc", "bc")
show('(?<!р|\*)г', *texts)

# Branches of different lengths in characters still have no one width.
show('(?<=(?:р|ab)c)d', "рcd")

# A binary subject is stepped back by bytes.
p "xabc".b =~ /(?<=(?:р|a)b)c/
p "xbbc".b =~ /(?<=(?:р|a)b)c/
p "ab".b =~ /(?<=(?:р|a))b/
begin
  p Regexp.new("(?<=(?:\xD1\x80|a)b)c".b, Regexp::NOENCODING)
rescue RegexpError
  puts "refused as bytes"
end
