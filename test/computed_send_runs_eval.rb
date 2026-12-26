# spinel: not-cruby -- CRuby runs the eval; Spinel raises NotImplementedError there
# A method only a send of a computed name calls, with an eval of a text the
# run gives or one written at the call: the program builds, the code ahead of
# it runs, and NotImplementedError, which a plain rescue leaves alone, is raised.
class Loader
  def load(type, *a) = send("load_#{type}", *a)
  def load_txt(f) = [:txt, f]
  def load_text(f)
    puts "load_text runs"
    puts eval((puts "argument"; f))
    puts "not reached"
  end
  def load_sum(f)
    x = Kernel.eval(f) + 1
    x * 2
  end
  def load_interp(f) = eval("1 + #{f}")
  def load_literal(f) = eval("def zz; end; 7")
  def load_block(f) = [1, 2].map { |x| x + eval(f) }
  def load_early(f)
    return :early if f == "e"
    eval(f)
  end
  def self.go(type, f) = send("load_#{type}", f)
  def self.load_klass(f) = eval("#{f}")
end
def try(l, type, arg)
  p l.load(type, arg)
rescue => e
  puts "rescued #{e.class}"
end
l = Loader.new
try(l, "txt", "q")
try(l, "early", "e")
%w[text sum interp literal block early].each do |type|
  begin
    try(l, type, "1")
  rescue NotImplementedError
    puts "#{type}: NotImplementedError"
  end
end
begin
  Loader.go("klass", "1")
rescue ScriptError => e
  puts "klass: #{e.class}"
end
