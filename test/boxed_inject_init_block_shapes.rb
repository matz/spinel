# inject and reduce with an initial value on a value of unknown type: every shape of the block's parameters
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class} #{e.message}"
end
S = Struct.new(:a, :b)
class Coll
  include Enumerable
  def each
    yield 1
    yield 2, 3
  end
end
[[6, 7], { a: 1, b: 2 }, 1..3, [], [[1, 2], [3, [4, 5]]], ["x", "y"], ["x"].each, S.new(8, 9), Coll.new, "a".."c", [1].lazy, nil, 5].each_with_index do |e, i|
  t("#{i} rest") { e.inject(5) { |*r| r } }
  t("#{i} rest reduce") { e.reduce([]) { |*r| r } }
  t("#{i} req rest") { e.inject(5) { |x, *y| [x, y] } }
  t("#{i} opt") { e.inject(5) { |x, y = 2| [x, y] } }
  t("#{i} opt2") { e.inject(5) { |x, y = 2, z = 3| [x, y, z] } }
  t("#{i} post") { e.inject(5) { |*x, y| [x, y] } }
  t("#{i} multi") { e.inject(5) { |x, (y, *z)| [x, y, z] } }
  t("#{i} three") { e.inject(5) { |x, y, z| [x, y, z] } }
  t("#{i} one") { e.inject(5) { |x| x } }
  t("#{i} kw") { e.inject(5) { |x, y, k: 1| [x, y, k] } }
  t("#{i} anon") { e.inject(5) { |x, *| x } }
  t("#{i} nums") { e.inject(5) { [_1, _2] } }
  t("#{i} break") { e.inject(5) { |*r| break r } }
  t("#{i} next") { e.inject(5) { |*r| next r.size; 1 } }
  t("#{i} str") { e.inject("s") { |*r| r } }
end
