# On nil, to_a and to_h of a variable that can hold a File answer empty, and any other Enumerable method's error names it.
f = ARGV.size > 5 ? File.open("/dev/null") : nil
def t = (yield) rescue puts($!.message)
t { p f.to_a }
t { p f.map { |l| l } }
t { p f.each_line.to_a }
t { p f.first }
t { p f.read }
t { p f.to_h { |l| [l, 1] } }
t { p f.entries }
t { p f.include?("a") }
