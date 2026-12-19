def t(l); r = yield; puts "#{l}: #{r.inspect}"; rescue Exception => e; puts "#{l}: #{e.class}: #{e.message[0,80]}"; end
class MyS < String; end
class MyP < String
  def each_line(*a, &b); super; end
  def each_char(&b); super; end
  def each_byte(&b); super; end
  def gsub(*a, &b); super; end
  def sub(*a, &b); super; end
  def scan(*a, &b); super; end
end
s = MyS.new("a\nb")
t("each_line") { r = []; s.each_line { |x| r << x }; r }
t("each_char") { r = []; s.each_char { |x| r << x }; r }
t("each_byte") { r = []; s.each_byte { |x| r << x }; r }
t("each_line sep") { r = []; s.each_line("b") { |x| r << x }; r }
t("each_line chomp") { r = []; s.each_line(chomp: true) { |x| r << x }; r }
t("each_with_index") { r = []; s.each_char.with_index { |x, i| r << [x, i] }; r }
t("gsub blk") { s.gsub(/a/) { |m| m.upcase } }
t("sub blk") { s.sub(/a/) { |m| m.upcase } }
t("scan blk") { r = []; s.scan(/\w/) { |m| r << m }; r }
t("each_grapheme") { r = []; s.each_grapheme_cluster { |x| r << x }; r }
t("each_codepoint") { r = []; s.each_codepoint { |x| r << x }; r }
t("upto") { r = []; MyS.new("a").upto("c") { |x| r << x }; r }
t("bytes blk") { s.bytes.map { |x| x } }
t("each_line ret") { s.each_line { }.class }
t("chars map") { s.chars.map(&:upcase) }
t("tr blk") { s.tr("a", "z") }
t("delete_prefix") { s.delete_prefix("a") }
t("sum") { s.sum }
t("lines") { s.lines }
t("enum each_char") { s.each_char.to_a }
t("enum each_line") { s.each_line.to_a }
p2 = MyP.new("a\nb")
t("P each_line") { r = []; p2.each_line { |x| r << x }; r }
t("P each_char") { r = []; p2.each_char { |x| r << x }; r }
t("P each_byte") { r = []; p2.each_byte { |x| r << x }; r }
t("P gsub") { p2.gsub(/a/) { |m| m.upcase } }
t("P sub") { p2.sub(/a/) { |m| m.upcase } }
t("P scan") { r = []; p2.scan(/\w/) { |m| r << m }; r }
t("P each_line args") { r = []; p2.each_line("b") { |x| r << x }; r }
u = MyS.new("é\nü")
t("uni each_char") { r = []; u.each_char { |x| r << x }; r }
t("uni each_line") { r = []; u.each_line { |x| r << x }; r }
t("uni each_byte") { r = []; u.each_byte { |x| r << x }; r }
t("break") { s.each_char { |x| break x.upcase if x == "\n" } }
t("raise in blk") { s.each_line { |x| raise "boom" } }
t("next") { r = []; s.each_char { |x| next if x == "\n"; r << x }; r }
t("empty") { r = []; MyS.new("").each_line { |x| r << x }; r }
t("self ret") { s.each_char { }.equal?(s) }
t("bang blk") { x = MyS.new("abc"); x.gsub!(/b/) { |m| m.upcase }; x }
t("class kept") { MyS.new("a").each_char { }.class }
t("scan class") { MyS.new("ab").scan(/b/) { }.class }
t("scan equal") { x = MyS.new("ab"); x.scan(/b/) { }.equal?(x) }
t("gsub modify") { x = MyS.new("abc"); x.gsub(/b/) { x << "z"; "y" } }
t("sub modify") { x = MyS.new("abc"); x.sub(/b/) { x << "z"; "y" } }
t("scan modify") { x = MyS.new("abc"); x.scan(/b/) { x << "z" } }
t("gsub same") { x = MyS.new("abc"); x.gsub(/b/) { x.upcase; "y" } }
t("gsub modify count") { n = 0; x = MyS.new("abab"); begin; x.gsub(/b/) { n += 1; x << "z"; "y" }; rescue RuntimeError; end; n }
t("each_char modify") { x = MyS.new("ab"); r = []; x.each_char { |c| r << c }; r }

# Kernel/BasicObject block methods keep the String subclass instance
class SubTag < String
  def tag = :subtag
  def []=(i, v)
    super(i, v.to_s)
  end
end
t("tap keeps subclass") { x = SubTag.new("xy"); y = x.tap { |d| d[0] = 5 }; [y.equal?(x), y.class, y.tag, y.to_s] }
t("then keeps subclass") { SubTag.new("q").then { |d| [d.class, d.tag] } }
t("instance_eval keeps subclass") { x = SubTag.new("q"); y = x.instance_eval { self }; [y.equal?(x), y.class, y.tag] }
t("instance_exec keeps subclass") { x = SubTag.new("q"); x.instance_exec(1) { |n| [self.class, tag, n] } }
t("define_singleton_method keeps subclass") { x = SubTag.new("q"); x.define_singleton_method(:extra) { [self.class, tag] }; x.extra }
t("chars blk ret") { x = SubTag.new("ab"); r = []; y = x.chars { |c| r << c }; [y.equal?(x), y.class, r] }
t("bytes blk ret") { x = SubTag.new("ab"); r = []; y = x.bytes { |b| r << b }; [y.equal?(x), y.class, r] }
t("split blk ret") { x = SubTag.new("a,b"); r = []; y = x.split(",") { |p| r << p }; [y.equal?(x), y.class, r] }
