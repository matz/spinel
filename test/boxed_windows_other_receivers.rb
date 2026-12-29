# The same calls on every other receiver an Array can hold.
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
class Each
  include Enumerable
  def each = (yield 1; yield 2; yield 3)
end
L = [5.., "z", [3, 1, 2], { a: 1, b: 2 }, Each.new, 1..4, nil]
[2, 3, 4, 5].each do |i|
  t("#{i} slice") { r = []; [L[i].each_slice(2) { |a| r << a }.equal?(L[i]), r] }
  t("#{i} cons") { r = []; [L[i].each_cons(2) { |a| r << a }.equal?(L[i]), r] }
  t("#{i} inject") { L[i].inject([]) { |s, x| s + [x] } }
  t("#{i} first") { L[i].inject { |s, x| [s, x] } }
  t("#{i} sort_by") { L[i].sort_by { |x| x.to_s } }
end
t("nil slice") { L[6].each_slice(2) { |a| a } }
t("nil inject") { L[6].inject(1) { |a, b| a } }
t("string sort_by") { L[1].sort_by { |a| a } }
t("beginless") { [(..3), 1][0].each_slice(2) { |a| break a } }
