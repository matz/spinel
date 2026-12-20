# A Range of Dates held as a boxed value (here because a DateTime with a start widens the Date type) answers the Enumerable methods that take a block.
require "date"
require "set"
d = Date.new(2024, 1, 1, 5)
r = (d..(d + 3))
def t(l)
  p [l, yield]
rescue NoMethodError => e
  puts "#{l}: NoMethodError"
end
t(:map) { r.map { |x| x.day } }
t(:map_sym) { r.map(&:day) }
t(:select) { r.select { |x| x.day.odd? }.map(&:day) }
t(:filter) { r.filter { |x| x.day.even? }.size }
t(:reject) { r.reject { |x| x.day.odd? }.size }
t(:each_with_index) { a = []; r.each_with_index { |x, i| a << [x.day, i] }; a }
t(:each_with_object) { r.each_with_object([]) { |x, m| m << x.day } }
t(:sum) { r.sum { |x| x.day } }
t(:count) { r.count { |x| x.day > 2 } }
t(:find) { r.find { |x| x.day == 3 }.to_s }
t(:any) { r.any? { |x| x.day == 3 } }
t(:all) { r.all? { |x| x.day > 0 } }
t(:none) { r.none? { |x| x.day > 9 } }
t(:min_by) { r.min_by { |x| -x.day }.to_s }
t(:max_by) { r.max_by { |x| -x.day }.to_s }
t(:sort_by) { r.sort_by { |x| -x.day }.map(&:day) }
t(:group_by) { r.group_by { |x| x.day.odd? }.keys }
t(:partition) { r.partition { |x| x.day.odd? }.map(&:size) }
t(:flat_map) { r.flat_map { |x| [x.day, 0] }.size }
t(:inject) { r.inject(0) { |s, x| s + x.day } }
t(:reduce) { r.reduce(0) { |s, x| s + x.day } }
t(:take_while) { r.take_while { |x| x.day < 3 }.size }
t(:drop_while) { r.drop_while { |x| x.day < 3 }.size }
t(:filter_map) { r.filter_map { |x| x.day if x.day.odd? } }
t(:each_slice) { r.each_slice(2).map { |a| a.size } }
t(:each_cons) { r.each_cons(2).to_a.size }
t(:zip) { r.zip(1..4).size }
t(:to_set) { r.to_set.size }
t(:tally) { r.map(&:day).tally.size }
t(:find_index) { r.find_index { |x| x.day == 3 } }
t(:min) { r.min.to_s }
t(:first2) { r.first(2).size }
t(:include) { r.include?(d + 1) }
t(:map!) { r.map! { |x| x } }
t(:select!) { r.select! { |x| x } }
t(:each_entry) { a = []; r.each { |x| a << x.day }; a }
t(:reverse_each) { a = []; r.reverse_each { |x| a << x.day }; a }
t(:step) { r.step(2).map(&:day) }
t(:lazy) { r.lazy.map(&:day).first(2) }
DateTime.new(2024, 1, 13, 0, 0, 0, 0, 20)
