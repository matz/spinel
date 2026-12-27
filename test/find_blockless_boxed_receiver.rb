# A blockless find or detect on a boxed receiver, with an ifnone and without:
# the Enumerator is the call's own, and a value with no walk raises its name.
class E
  include Enumerable
  def each; yield 1; yield 2; self; end
end
class F
  include Enumerable
  def each; return to_enum(:each) unless block_given?; yield 5; self; end
end
class N; end
ifn = -> { :none }
xs = [[1, 2], { a: 1 }, 1..3, 1.0..2.0, "a".."c", [7].each, E.new, F.new, "abc", nil, 4, :s, N.new, (1..), {b: 2}.each]
xs.each do |x|
  begin
    e = x.find(ifn)
    p e.class, e.size
    s = e.inspect.gsub(/#<Proc:.*?\)>/, "ifn").gsub(/0x\h+/, "X"); puts s
    p e.next
    p e.each { |v| false } unless x.is_a?(Range) && (x.end.nil? || x.begin.is_a?(Float))
  rescue NoMethodError, TypeError => e
    puts "#{e.class}: #{e.message}"
  end
end
p [1, 2].find(ifn).inspect.sub(/0x\h+.*/, ""), [1, 2].detect(ifn).size
begin; nil.find(4); rescue NoMethodError => e; puts e.message; end
begin; "a".detect(4); rescue NoMethodError => e; puts e.message; end
xs.each_with_index do |x, i|
  begin
    e = x.find
    p i, e.size
    s = e.inspect.gsub(/#<Proc:.*?\)>/, "ifn").gsub(/0x\h+/, "X"); puts s
    p e.next
    p e.each { |v| false } unless x.is_a?(Range) && (x.end.nil? || x.begin.is_a?(Float))
  rescue NoMethodError, TypeError => e
    puts "#{e.class}: #{e.message}"
  end
end
p [1, 2].find.inspect.sub(/0x\h+.*/, ""), [1, 2].detect.size
begin; nil.find; rescue NoMethodError => e; puts e.message; end
begin; "a".detect; rescue NoMethodError => e; puts e.message; end
def pick(n) = n == 0 ? [1, 2] : "abc"
begin; pick(1).find(4); rescue NoMethodError => e; puts e.message; end
begin; pick(1).detect(4); rescue NoMethodError => e; puts e.message; end
