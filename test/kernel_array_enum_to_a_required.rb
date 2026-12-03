# Kernel#Array asks an Enumerable's own to_a with no argument, as CRuby's does:
# one that needs an argument is CRuby's ArgumentError, not the enumeration;
# one with only optional parameters answers with its defaults.
class En
  include Enumerable
  def each; yield 1; yield 2; end
  def to_a(x); [x]; end
end
class EnOpt
  include Enumerable
  def each; yield 1; yield 2; end
  def to_a(x = 5); [x]; end
end
def through(o)
  Array(o)
end
[-> { Array(En.new) }, -> { through(En.new) }, -> { [*En.new] },
 -> { Array(EnOpt.new) }, -> { through(EnOpt.new) }, -> { [*EnOpt.new] }].each do |f|
  begin
    p f.call
  rescue ArgumentError => e
    puts "#{e.class}: #{e.message}"
  end
end
