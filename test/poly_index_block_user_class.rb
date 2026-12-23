# index { } and rindex { } on a boxed receiver that is a program object:
# the class's own method runs, and any other class raises NoMethodError.
class OnlyRindex; def rindex = 5; end
class OwnIndex; def index; yield 1; 7; end; end
class Each
  include Enumerable
  def each; yield 1; yield 2; end
end
class MySet < Set; end
Pt = Struct.new(:a, :b)

def try
  p yield
rescue NoMethodError => e
  puts "NoMethodError: #{e.message.sub(/ for an instance of .*/, "")}"
end

only = [OnlyRindex.new, [1, 2]]
own = [OwnIndex.new, [3, 4]]
each = [Each.new, [5, 6]]
set = [MySet.new([1]), [7, 8]]
pt = [Pt.new(1, 2), [9, 10]]

try { only[0].rindex { } }
try { only[0].index { } }
try { only[0].send(:rindex) { } }
try { only[0].send(:index) { } }
try { own[0].index { |x| x } }
try { own[0].rindex { } }
try { each[0].index { } }
try { each[0].rindex { } }
try { each[0].find_index { |x| x == 2 } }
try { each[0].send(:index) { } }
try { each[0].send(:rindex) { } }
try { set[0].index { } }
try { set[0].rindex { } }
try { set[0].send(:index) { } }
try { pt[0].index { } }
try { pt[0].rindex { } }

[only, own, each, set, pt].each do |pair|
  try { pair[1].index { |x| x.even? } }
  try { pair[1].rindex { |x| x.odd? } }
end
