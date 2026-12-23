def t(label)
  p [label, yield]
rescue => e
  p [label, e.class, e.message]
end
S = Struct.new(:a, :b)
vals = [nil, [1, 2]]
v = vals[0]
o = Object.new
t(:rindex_blk) { v.rindex { |x| x } }
t(:rindex_arg) { v.rindex(1) }
t(:rindex_amp) { pr = proc { |x| x }; v.rindex(&pr) }
t(:to_h_blk) { v.to_h { |x| [x, x] } }
t(:to_h_empty) { v.to_h { } }
t(:to_h) { v.to_h }
t(:index_blk) { v.index { |x| x } }
w = vals[1]
t(:w_rindex) { w.rindex { |x| x == 2 } }
t(:w_to_h) { w.to_h { |x| [x, x] } }
t(:safe_rindex) { v&.rindex { |x| x } }
t(:safe_to_h) { v&.to_h { |x| [x, x] } }
t(:hash_to_h) { {a: 1}.then { |h| [h, nil].first.to_h { |k, val| [val, k] } } }
t(:struct_to_h) { S.new(1, 2).then { |s| [s, nil].first.to_h { |k, val| [k, val] } } }
t(:string_rindex) { ["abcabc", nil].first.rindex("b") }
hv = [{a: 1}, [1, 2]][0]
rv = [(1..3), [1, 2]][0]
t(:hash_rindex) { hv.rindex { |x| x } }
t(:hash_rindex_pair) { hv.rindex { |k, val| val == 1 } }
t(:hash_index) { hv.index { |x| x } }
t(:hash_rindex_amp) { pr = proc { |x| x }; hv.rindex(&pr) }
t(:hash_index_amp) { pr = proc { |x| x }; hv.index(&pr) }
t(:hash_find_index) { hv.find_index { |x| x } }
t(:range_rindex) { rv.rindex { |x| x } }
t(:range_index) { rv.index { |x| x } }

require "set"
Pt = Struct.new(:a, :b)
mixed = [Pt.new(1, 2), Set[1, 2], [1, 2].each, [1, 2]]
[0, 1, 2].each do |i|
  v = mixed[i]
  [:index, :rindex].each do |m|
    begin
      p(m == :index ? v.index { |x| x == 2 } : v.rindex { |x| x == 2 })
    rescue NoMethodError => e
      puts e.message
    end
  end
  p v.find_index { |x| x == 2 }
end
p mixed[3].index { |x| x == 2 }
p mixed[3].rindex { |x| x == 1 }
