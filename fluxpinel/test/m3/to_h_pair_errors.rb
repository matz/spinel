def t(label)
  p [label, yield]
rescue => e
  p [label, e.class, e.message]
end
class Mm
  def method_missing(n, *a) = n == :to_ary ? [:k, :v] : super
  def respond_to_missing?(n, priv = false) = n == :to_ary || super
end
class Rt
  def to_ary = [:r, 1]
end
class Bad
  def to_ary = 5
end
class Nl
  def to_ary = nil
end
[[:range, (1..2)], [:enum, [1, 2].each], [:struct, Struct.new(:a, :b).new(1, 2)], [:hash, {a: 1}]].each do |nm, e|
  t("#{nm}_nil") { e.to_h { nil } }
  t("#{nm}_int") { e.to_h { 3 } }
  t("#{nm}_str") { e.to_h { "s" } }
  t("#{nm}_sym") { e.to_h { :s } }
  t("#{nm}_flt") { e.to_h { 1.5 } }
  t("#{nm}_true") { e.to_h { true } }
  t("#{nm}_len3") { e.to_h { [1, 2, 3] } }
  t("#{nm}_len1") { e.to_h { [1] } }
  t("#{nm}_obj") { e.to_h { Object.new } }
  t("#{nm}_mm") { e.to_h { Mm.new } }
  t("#{nm}_rt") { e.to_h { Rt.new } }
  t("#{nm}_bad") { e.to_h { Bad.new } }
  t("#{nm}_nl") { e.to_h { Nl.new } }
  t("#{nm}_hash") { e.to_h { {a: 1} } }
end
t(:arr_sym) { [1].to_h { :s } }
t(:arr_nl) { [1].to_h { Nl.new } }
t(:arr_hash) { [1].to_h { {a: 1} } }
t(:arr_flt) { [1].to_h { 1.5 } }
t(:each_slice) { [1, 2].each_slice(1).to_h { nil } }
t(:each_with_index) { [1, 2].each_with_index.to_h { nil } }
t(:array_nil) { [1, 2].to_h { nil } }
t(:array_int) { [1, 2].to_h { 3 } }
t(:array_str) { [1].to_h { "s" } }
t(:array_len) { [1].to_h { [1, 2, 3] } }
t(:array_len_second) { [1, 2].to_h { |x| x == 1 ? [1, 1] : [2] } }
t(:array_obj) { [1].to_h { Object.new } }
t(:array_mm) { [1].to_h { Mm.new } }
t(:array_rt) { [1].to_h { Rt.new } }
t(:array_bad) { [1].to_h { Bad.new } }
t(:range_nil) { (1..2).to_h { nil } }
t(:hash_nil) { {a: 1}.to_h { nil } }
t(:enum_nil) { [1].each.to_h { nil } }
t(:noblock_mm) { [Mm.new].to_h }
t(:noblock_nil) { [nil].to_h }
t(:noblock_int) { [[1, 2], 3].to_h }
