# public_method on a value of more than one class asks the visibility each arm's class has where it runs, as on a
# value of one class: a word or a def under a condition counts only if it ran. A name of its own per section, so one
# section's captures do not keep the cells another needs.
class Sym
  def a = 1
  private :a if ARGV.empty?
end
class SymSub < Sym; end
class SymOff
  def b = 2
  private :b if ARGV.size == 9
end
class Word
  private if ARGV.empty?
  def c = 3
end
class Idef
  if ARGV.empty?
    private def d = 4
  end
end
class IdefOff
  if ARGV.size == 9
    private def e = 5
  end
end
class Bare
  if ARGV.empty?
    private
    def f = 6
  end
end
class BareOff
  if ARGV.size == 9
    private
    def g = 7
  end
end

def t(label)
  puts "#{label}: #{yield}"
rescue NameError => e
  puts "#{label}: #{e.message}"
end

o1 = Sym.new
t("sym static") { o1.public_method(:a).call }
o2 = [Sym.new, 1][ARGV.size]
t("sym boxed") { o2.public_method(:a).call }
o3 = SymSub.new
t("sym subclass static") { o3.public_method(:a).call }
o4 = [SymOff.new, 1][ARGV.size]
t("sym off boxed") { o4.public_method(:b).call }
o5 = [Word.new, 1][ARGV.size]
t("word boxed") { o5.public_method(:c).call }
o6 = Idef.new
t("idef static") { o6.public_method(:d).call }
o7 = [Idef.new, 1][ARGV.size]
t("idef boxed") { o7.public_method(:d).call }
o8 = IdefOff.new
t("idef off static") { o8.public_method(:e).call }
o9 = [IdefOff.new, 1][ARGV.size]
t("idef off boxed") { o9.public_method(:e).call }
o10 = [Bare.new, 1][ARGV.size]
t("bare boxed") { o10.public_method(:f).call }
o11 = BareOff.new
t("bare off static") { o11.public_method(:g).call }
o12 = [BareOff.new, 1][ARGV.size]
t("bare off boxed") { o12.public_method(:g).call }
