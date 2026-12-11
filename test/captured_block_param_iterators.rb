# spinel: gc-stress
def keep(&b) = b
def pick(s) = ARGV.empty? ? s : 1
def pair_of(k, v) = [k, v]

class MapBangBag
  def initialize(a) = @a = a
  def map!
    @a.map! { |x| yield x }
    self
  end
end
class IeBox
  def initialize = @v = 5
  def v = @v
end
IeStruct = Struct.new(:a, :b)

def rev_each; r = []; (..3).reverse_each { |x| r << keep { x }; break if x <= 1 }; r.map(&:call); end
def rev_each_local; r = []; (..3).reverse_each { |x; y| y = x; r << keep { y }; break if x <= 1 }; r.map(&:call); end
def rev_each_masgn_index; g = {}; (..2).reverse_each { |i| b, g[b] = i, i * 10; break if i <= 0 }; g; end
def array_new_masgn_index; h = {}; Array.new(3) { |i| a, h[a] = i, i * 10 }; h; end
def array_new_masgn_rhs = Array.new(2) { |i; x| a, b = (if i == 99; x, y = 7, 8; end), 0; x ||= i + 1; x }
def scan_rows(s); r = []; s.scan(/(\d)(.)/) { |a, b| r << keep { [a, b] } }; r.map(&:call); end
def scan_row(s); r = []; s.scan(/(\d)(.)/) { |m| r << keep { m } }; r.map(&:call); end
def poly_scan(s); r = []; pick(s).scan(/\d/) { |m| r << keep { m } }; r.map(&:call); end
def poly_scan_string(s); r = []; pick(s).scan("1") { |m| r << keep { m } }; r.map(&:call); end
def poly_scan_rows(s); r = []; pick(s).scan(/(\d)(.)/) { |a, b| r << keep { [a, b] } }; r.map(&:call); end
def poly_scan_local(s); r = []; pick(s).scan(/\d/) { |m; y| y = m; r << keep { y } }; r.map(&:call); end
def transform_values_kept(h); r = []; h.transform_values { |v| r << keep { v }; v }; r.map(&:call); end
def transform_keys_kept(h); r = []; h.transform_keys { |k| r << keep { k }; k }; r.map(&:call); end
def transform_values_local(h); r = []; h.transform_values { |v; y| y = v; r << keep { y }; v }; r.map(&:call); end
def transform_keys_local(h); r = []; h.transform_keys { |k; y| y = k; r << keep { y }; k }; r.map(&:call); end
def int_chunk_inspect(xs); r = []; s = xs.chunk { |x| r << keep { x }; x / 2 }.to_a.inspect; [s, r.map(&:call)]; end
def int_chunk_inspect_local(xs); r = []; s = xs.chunk { |x; y| y = x; r << keep { y }; x / 2 }.to_a.inspect; [s, r.map(&:call)]; end
def int_chunk(xs); r = []; a = xs.chunk { |x| r << keep { x }; x / 2 }.to_a; [a, r.map(&:call)]; end
def int_slice_when(xs); r = []; a = xs.slice_when { |a, b| r << keep { a }; b != a + 1 }.to_a; [a, r.map(&:call)]; end
def hash_chunk(h); r = []; a = h.chunk { |k, v| r << keep { v }; v.odd? }.to_a; [a, r.map(&:call)]; end
def hash_chunk_key(h); r = []; a = h.chunk { |k, v| r << keep { k }; v.odd? }.to_a; [a, r.map(&:call)]; end
def hash_chunk_local(h); r = []; a = h.chunk { |k, v; y| y = v; r << keep { y }; v.odd? }.to_a; [a, r.map(&:call)]; end
def poly_chunk(xs); r = []; a = xs.chunk { |x| r << keep { x }; x.is_a?(Integer) }.to_a; [a, r.map(&:call)]; end
def poly_slice_before(xs); r = []; a = xs.slice_before { |x| r << keep { x }; x == 3 }.to_a; [a, r.map(&:call)]; end
def poly_slice_after(xs); r = []; a = xs.slice_after { |x| r << keep { x }; x == 3 }.to_a; [a, r.map(&:call)]; end
def poly_slice_when(xs); r = []; a = xs.slice_when { |a, b| r << keep { a }; a != b }.to_a; [a, r.map(&:call)]; end
def poly_chunk_while(xs); r = []; a = xs.chunk_while { |a, b| r << keep { a }; a == b }.to_a; [a, r.map(&:call)]; end
def poly_chunk_local(xs); r = []; a = xs.chunk { |x; y| y = x; r << keep { y }; x.is_a?(Integer) }.to_a; [a, r.map(&:call)]; end
def poly_slice_before_local(xs); r = []; a = xs.slice_before { |x; y| y = x; r << keep { y }; x == 3 }.to_a; [a, r.map(&:call)]; end
def poly_slice_when_local(xs); r = []; a = xs.slice_when { |a, b; y| y = a; r << keep { y }; a != b }.to_a; [a, r.map(&:call)]; end
def poly_rindex(xs); r = []; v = pick(xs).rindex { |x| r << keep { x }; x == 2 }; [v, r.map(&:call)]; end
def poly_rindex_local(xs); r = []; v = pick(xs).rindex { |x; y| y = x; r << keep { y }; x == 2 }; [v, r.map(&:call)]; end
def poly_map_bang_kept(o); r = []; o.map! { |x| r << keep { x }; x }; r.map(&:call); end
def poly_map_bang_local(o); r = []; o.map! { |x; y| y = x; r << keep { y }; x }; r.map(&:call); end
def merge_boxed_kept(a, b); r = []; h = pick(a).merge(pick(b)) { |k, o, n| r << keep { k }; o + n }; [h, r.map(&:call)]; end
def merge_boxed_local(a, b); r = []; h = pick(a).merge(pick(b)) { |k, o, n; y| y = k; r << keep { y }; o + n }; [h, r.map(&:call)]; end
def merge_boxed_or_assign(a, b); r = []; h = pick(a).merge(pick(b)) { |k, o, n| y ||= k; r << y; o + n }; [h, r]; end
def merge_bang_kept; r = []; a = { "a" => 1, "b" => 2 }; a.merge!({ "a" => 10, "b" => 20 }) { |k, o, n| r << keep { k }; o + n }; [a, r.map(&:call)]; end
def merge_bang_local; r = []; a = { "a" => 1, "b" => 2 }; a.merge!({ "a" => 10, "b" => 20 }) { |k, o, n; y| y = k; r << keep { y }; o + n }; [a, r.map(&:call)]; end
def merge_bang_poly_kept; r = []; a = { "a" => 1, "b" => "s" }; a.merge!({ "a" => "X", "b" => "Y" }) { |k, o, n| r << keep { [k, o, n] }; n }; [a, r.map(&:call)]; end
def merge_bang_poly_local; r = []; a = { "a" => 1, "b" => "s" }; a.merge!({ "a" => 10, "b" => 20 }) { |k, o, n; y| y = k; r << keep { y }; n }; [a, r.map(&:call)]; end
def merge_poly_hash_kept; r = []; h = { 1 => 1, "b" => 2 }.merge({ 1 => 10, "b" => 20 }) { |k, o, n| r << keep { k }; o + n }; [h, r.map(&:call)]; end
def merge_poly_hash_local; r = []; h = { 1 => 1, "b" => 2 }.merge({ 1 => 10, "b" => 20 }) { |k, o, n; y| y = k; r << keep { y }; o + n }; [h, r.map(&:call)]; end
def merge_poly_hash_tail; h = { a: 1, b: 1, "c" => :c }; m = h.merge({ a: 2, b: 3 }) { |k, o, n| x = n; -> { x } }; [m[:a].call, m[:b].call]; end
def hash_fetch_kept;h = { "a" => 1 }; %w[x y].map { |n| h.fetch(n) { |k| keep { k } } }.map(&:call); end
def hash_fetch_local; h = { "a" => 1 }; %w[x y].map { |n| h.fetch(n) { |k; w| w = k + "1"; keep { w } } }.map(&:call); end
def hash_fetch_int_kept; h = { 1 => 10 }; [5, 6].map { |n| h.fetch(n) { |k| keep { k } } }.map(&:call); end
def hash_delete_kept; h = { "a" => 1 }; %w[x y].map { |n| h.delete(n) { |k| keep { k } } }.map(&:call); end
def hash_delete_local; h = { "a" => 1 }; %w[x y].map { |n| h.delete(n) { |k; w| w = k + "1"; keep { w } } }.map(&:call); end
def catch_tag_kept; r = []; catch(:zebra) { |tag| r << keep { tag }; 1 }; catch(:yak) { |tag| r << keep { tag }; 1 }; r.map(&:call); end
def catch_fresh_tag_kept; r = []; 3.times { catch { |tag| r << keep { tag.nil? }; 1 } }; r.map(&:call); end
def catch_local; r = []; 3.times { |i| catch(:t) { |tag; y| y = i; r << keep { y }; 1 } }; r.map(&:call); end
def catch_body_local; r = []; 3.times { |i| catch(:t) { x = i; r << keep { x }; 1 } }; r.map(&:call); end
def env_delete_kept; r = []; %w[SPINEL_NO_SUCH_1 SPINEL_NO_SUCH_2].each { |n| ENV.delete(n) { |k| r << keep { k }; k } }; r.map(&:call); end
def env_delete_local; r = []; %w[SPINEL_NO_SUCH_1 SPINEL_NO_SUCH_2].each { |n| ENV.delete(n) { |k; y| y = k; r << keep { y }; k } }; r.map(&:call); end
def env_delete_lambda; es = []; v = %w[SPINEL_NO_SUCH_1 SPINEL_NO_SUCH_2].map { |n| ENV.delete(n) { |key| es << -> { key }; key + "!" } }; [v, es.map(&:call)]; end
def delete_miss_local; r = []; a = [1, 2, 3]; [7, 8].each { |n| a.delete(n) { |x; y| y = x; r << keep { y }; 0 } }; r.map(&:call); end
def delete_miss_body_local; r = []; a = [1, 2, 3]; [7, 8].each { |n| a.delete(n) { |x| z = x; r << keep { z }; 0 } }; r.map(&:call); end
def delete_unlike_needle_local; r = []; a = [1, 2, 3]; ["p", "q"].each { |n| a.delete(n) { |x; y| y = x; r << keep { y }; 0 } }; r.map(&:call); end
def delete_str_array_local; r = []; a = ["a", "b"]; ["p", "q"].each { |n| a.delete(n) { |x; y| y = x; r << keep { y }; 0 } }; r.map(&:call); end
def delete_poly_array_local; r = []; a = [1, "a", :b]; [7, 8].each { |n| a.delete(n) { |x; y| y = x; r << keep { y }; 0 } }; r.map(&:call); end
def delete_unread_local; r = []; a = [1, 2, 3]; [7, 8].each { |n| a.delete(n) { |x; y| r << y; y = x; 0 } }; r; end
def fetch_values_local; r = []; [1, 2, 3].fetch_values(5, 6) { |i; y| y = i; r << keep { y }; 0 }; r.map(&:call); end
def fetch_values_kept; r = []; [1, 2, 3].fetch_values(5, 6) { |i| r << keep { i }; 0 }; r.map(&:call); end
def array_fetch_local; r = []; a = [1, 2, 3]; [10, 11].each { |i| r << a.fetch(i) { |k; y| y = k; keep { y } } }; r.map(&:call); end
def array_fetch_kept; r = []; a = [1, 2, 3]; [10, 11].each { |i| r << a.fetch(i) { |k| keep { k } } }; r.map(&:call); end
def array_fetch_body_local; r = []; a = ["a", "b"]; [10, 11].each { |i| r << a.fetch(i) { |k| z = k; keep { z } } }; r.map(&:call); end
def poly_array_fetch_local; r = []; a = [1, "a", :b]; [10, 11].each { |i| r << a.fetch(i) { |k; y| y = k; keep { y } } }; r.map(&:call); end
def struct_to_h_local; r = []; IeStruct.new(1, 2).to_h { |k, v; y| y = v; r << keep { y }; pair_of(k, v) }; r.map(&:call); end
def struct_to_h_body_local; r = []; IeStruct.new(1, 2).to_h { |k, v| z = v; r << keep { z }; pair_of(k, v) }; r.map(&:call); end
def instance_eval_object_local; r = []; [1, 2].each { |i| r << IeBox.new.instance_eval { |o; y| y = i; lambda { y } } }; r.map(&:call); end
def instance_eval_object_body_local; r = []; [1, 2].each { |i| r << IeBox.new.instance_eval { z = i; lambda { z } } }; r.map(&:call); end
def instance_eval_object_unread_local; r = []; [1, 2].each { |i| r << IeBox.new.instance_eval { |o; y| w = y; y = i; w } }; r; end
def instance_exec_object_local; r = []; [1, 2].each { |i| r << IeBox.new.instance_exec(i) { |a; y| y = a; lambda { y } } }; r.map(&:call); end
def instance_eval_value_local; r = []; [1, 2].each { |i| r << "s".instance_eval { |o; y| y = i; lambda { y } } }; r.map(&:call); end
def instance_eval_value_body_local; r = []; [1, 2].each { |i| r << 7.instance_eval { z = i; lambda { z } } }; r.map(&:call); end
def instance_exec_value_local; r = []; [1, 2].each { |i| r << "s".instance_exec(i) { |a; y| y = a; lambda { y } } }; r.map(&:call); end
def instance_exec_value_unread_local; r = []; [1, 2].each { |i| r << 7.instance_exec(i) { |a; y| w = y; y = a; w } }; r; end
def class_eval_body_local; r = []; [1, 2].each { |i| r << IeBox.class_eval { z = i; lambda { z } } }; r.map(&:call); end
def class_exec_local; r = []; [1, 2].each { |i| r << IeBox.class_exec(i) { |a; y| y = a; lambda { y } } }; r.map(&:call); end
def class_exec_unread_local; r = []; [1, 2].each { |i| r << IeBox.class_exec(i) { |a; y| w = y; y = a; w } }; r; end
def class_exec_param; r = []; [1, 2].each { |i| r << IeBox.class_exec(i) { |a| lambda { a } } }; r.map(&:call); end
def instance_exec_value_param; r = []; [1, 2].each { |i| r << "s".instance_exec(i) { |a| lambda { a } } }; r.map(&:call); end
def instance_eval_value_or_assign = [3, 4].map { |i| "s".instance_eval { w ||= i; [w, size] } }
def class_eval_or_assign = [3, 4].map { |i| IeBox.class_eval { w ||= i; w } }
def synchronized_local; m = Mutex.new; r = []; [0, 1].each { |i| m.synchronize { |;y| y = i; r << keep { y } } }; r.map(&:call); end
def poly_match_param(xs); r = []; xs.each { |s| pick(s).match(/./) { |md| r << keep { md[0] } } }; r.map(&:call); end
def poly_match_local(xs); r = []; xs.each { |s| pick(s).match(/./) { |md; y| y = md[0]; r << keep { y } } }; r.map(&:call); end
def when_lambda_param; r = []; [1, 2].each { |i| case i when ->(x) { r << keep { x }; true } then 1 end }; r.map(&:call); end
def when_lambda_local; r = []; [1, 2].each { |i| case i when ->(x; y) { y = x; r << keep { y }; true } then 1 end }; r.map(&:call); end
def when_lambda_body_local; r = []; ["a", "b"].each { |i| case i when ->(x) { z = x; r << keep { z }; true } then 1 end }; r.map(&:call); end

p rev_each, rev_each_local, rev_each_masgn_index, array_new_masgn_index, array_new_masgn_rhs
p scan_rows("1a2b"), scan_row("1a2b")
p poly_scan("a1b2"), poly_scan_string("a1b1"), poly_scan_rows("1a2b"), poly_scan_local("a1b2")
p transform_values_kept({ a: 1, b: 2 }), transform_keys_kept({ a: 1, b: 2 })
p transform_values_local({ a: 1, b: 2 }), transform_keys_local({ a: 1, b: 2 })
p transform_values_kept({ "a" => 1, "b" => 2 }), transform_keys_kept({ "a" => 1, "b" => 2 })
p int_chunk_inspect([1, 2, 3, 4]), int_chunk_inspect_local([1, 2, 3, 4])
p int_chunk([1, 2, 3, 4]), int_slice_when([1, 2, 4, 5])
p hash_chunk({ a: 1, b: 3, c: 2 }), hash_chunk_key({ "a" => 1, "b" => 3 }), hash_chunk_local({ a: 1, b: 3, c: 2 })
xs = [1, "a", 3, 3, "b", "b"]
p poly_chunk(xs), poly_slice_before(xs), poly_slice_after(xs), poly_slice_when(xs), poly_chunk_while(xs)
p poly_chunk_local(xs), poly_slice_before_local(xs), poly_slice_when_local(xs)
p poly_rindex([1, 2, 3]), poly_rindex_local([1, 2, 3])
p poly_map_bang_kept([1, 2, 3]), poly_map_bang_kept(MapBangBag.new([4, 5]))
p poly_map_bang_local([1, 2, 3]), poly_map_bang_local(MapBangBag.new([4, 5]))
a, b = { "a" => 1, "b" => 2 }, { "a" => 10, "b" => 20 }
p merge_boxed_kept(a, b), merge_boxed_local(a, b), merge_boxed_or_assign(a, b)
p merge_bang_kept, merge_bang_local, merge_bang_poly_kept, merge_bang_poly_local
p merge_poly_hash_kept, merge_poly_hash_local, merge_poly_hash_tail
p hash_fetch_kept, hash_fetch_local, hash_fetch_int_kept, hash_delete_kept, hash_delete_local
p catch_tag_kept, catch_fresh_tag_kept, catch_local, catch_body_local
p env_delete_kept, env_delete_local, env_delete_lambda
p delete_miss_local, delete_miss_body_local, delete_unlike_needle_local
p delete_str_array_local, delete_poly_array_local, delete_unread_local
p fetch_values_local, fetch_values_kept
p array_fetch_local, array_fetch_kept, array_fetch_body_local, poly_array_fetch_local
p struct_to_h_local, struct_to_h_body_local
p instance_eval_object_local, instance_eval_object_body_local, instance_eval_object_unread_local, instance_exec_object_local
p instance_eval_value_local, instance_eval_value_body_local, instance_exec_value_local, instance_exec_value_unread_local
p class_eval_body_local, class_exec_local, class_exec_unread_local
p class_exec_param, instance_exec_value_param, instance_eval_value_or_assign, class_eval_or_assign
p synchronized_local
p poly_match_param(["ab", "cd"]), poly_match_local(["ab", "cd"])
p when_lambda_param, when_lambda_local, when_lambda_body_local
