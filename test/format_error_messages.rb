# A malformed format raises with the words of CRuby, whichever of its faults comes first,
# and `%1$%` is a percent sign.
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
class Seven; def to_int = 7; end
t("lit pct") { "%1$%" % 1 }
t("lit two") { "%1$1$s" % "foo" }
t("lit mix") { "%1$s %s" % ["a"] }
t("lit nl") { "%\n" % [] }
t("lit 5%") { format("%5%") }
t("lit sp") { format("% ") }
t("lit <") { "%<a" % {a: 1} }
t("lit {") { "%{a" % {a: 1} }
t("lit . nl") { "%.\n3f" % 1.0 }
t("lit y") { format("%y", 1) }
t("lit y none") { format("%y") }
t("lit f") { format("%5.1f|%-8.2e|%+g", 1.25, 1.5, 2.0) }
t("lit after <>") { format("%<a><b>d", a: 1, b: 2) }
t("nonascii") { "%é" % [1] }
t("tab") { "%\t" % [1] }
t("0$") { "%*0$d" % [1] }
t("*N$") { "%*2$d|" % [1, 5] }
t("*1$.*2$3$") { "%*1$.*2$3$d|" % [8, 4, 12] }
t("neg star") { "%*d|%-*d|" % [-5, 1, 5, 2] }
t("neg prec") { "%.*f|" % [-2, 1.5] }
t("star obj") { "%*d|" % [Seven.new, 1] }
t("star nil") { "%*d|" % [nil, 1] }
t("star str") { "%*d|" % ["5", 1] }
t("star float") { "%*d|" % [5.9, 1] }
t("many zeros") { "%#{"0" * 80}5d" % [1] }
t("many flags") { "%#{"+ -#" * 20}8d|" % [1] }
t("long name") { "%<#{"b" * 70}>d" % {("b" * 70).to_sym => 3} }
t("long name missing") { "%{#{"c" * 70}}" % {a: 3} }
t("name flags") { "%-5<a>s|%05<a>d|%<a>5.1f|%5{a}|%-5{a}|" % {a: 3} }
t("name utf8") { "%<é>d %{é}" % {é: 3} }
t("not hash") { "%<a>d" % [1] }
t("nul") { "a\0b%d" % [1] }
t("pct nul") { "%\0" % [1] }
t("binary") { ("%s" % ["\xFF".b]).encoding }
t("c") { "%c|%3c|%-3c|" % ["x", 65, "é"] }
t("p") { "%p %10p|" % [nil, "a"] }
t("u") { "%u %5u" % [-3, 4] }
t("x") { "%x %#x %08b %+x %o" % [255, 255, 5, -255, -8] }
t("many args") { "%s %s" % [1, 2, 3] }
t("empty name") { "%<>d" % {a: 1} }
# every format of two pieces
pieces = ["%", "5", ".", "*", "1$", "2$", "-", "s", "<a>", "{a}", "<a", "\n", "y"]
[[], [7], [{a: 9}]].each do |args|
  pieces.each do |x|
    puts "#{args.inspect} %#{x.inspect[1..-2]}: " + pieces.map { |y|
      begin
        ("%" + x + y) % args
      rescue ArgumentError, KeyError, TypeError => e
        e.message
      end
    }.uniq.inspect
  end
end
# (a name that holds a NUL is looked up whole)
H = { a: 9, "a\0b".to_sym => 3 }
t("nul name") { "%<a\0b>d" % H }
t("nul brace") { "%{a\0b}" % H }
t("nul missing") { "%<a\0c>d" % H }
t("nul plain") { "%<a>d" % H }
