# An object of a compiled class under String, Array or Hash
# (test/kernel/app.rb) in a script: its class, its own methods, and those of
# the builtin class. Only make test-host runs this file, and CRuby requires
# the kernel for its answer.

w = FxKernel.word
p w.class, w.is_a?(String), w.is_a?(FxKernel::Word), w.instance_of?(String), FxKernel::Word === w, String === w
p w.parts, w.count_with, w.count_with(5), w.respond_to?(:parts), w.respond_to?(:upcase)
w.each_part { |x| puts x }
p w.size, w, w + "!", w == "a(one two)", w.upcase.class, w.to_s
puts w
p [[w]].flatten[0].class, [w].map(&:class), [w, 1].first.parts, { k: w }[:k].class
p FxKernel.word?(w), FxKernel.word?([w].flatten[0]), FxKernel.word?("a")
case w
when FxKernel::Word then puts "a word"
end

r = FxKernel.rows
p r.class, r, r.total, r.title, r.size, r.map { |x| x + 1 }.class, r.is_a?(Array)
r.title = "u"
r << 3
p r.title, r.total

o = FxKernel.opts
p o.class, o, o.flag?(:v), o.flag?(:w), o[:v], o.is_a?(Hash)

p FxKernel::Word.superclass, FxKernel::Word.ancestors.take(2), FxKernel::Rows.superclass
# a script reopens the class, and gives one object a method
class FxKernel::Word
  def loud = upcase + "!"
end
p w.loud, FxKernel.word.loud
def w.only = parts.size
p w.only, w.class
p w.frozen?, w.dup.class, w.dup.parts, w.hash == "a(one two)".hash, w.eql?("a(one two)"), { "a(one two)" => 1 }[w]
p "a(one two)" == w, "x#{w}", [w].include?("a(one two)"), w =~ /one/, w.sub("one", "1").class
p r.dup.class, r.first, r + [9], r == [1, 2, 3], r.each_slice(2).to_a, [r].flatten
p o.keys, o.dup.class, o.dup.flag?(:v), w.clone.class, w.clone.only
begin
  FxKernel.word.nope
rescue NoMethodError => e
  puts e.message
end
# plain values stay plain
p "s".class, [1].class, { a: 1 }.class
