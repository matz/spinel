module M
  def ok = 1
end

[
  [:fsl_lit, -> { "lit".extend(M).ok }],
  [:mut_str, -> { (+"lit").extend(M).ok }],
  [:dup_str, -> { "lit".dup.extend(M).ok }],
  [:dup_frz_str, -> { "lit".dup.freeze.extend(M) }],
  [:frz_obj, -> { Object.new.freeze.extend(M) }],
  [:frz_ary, -> { [].freeze.extend(M) }],
  [:frz_hsh, -> { {}.freeze.extend(M) }],
  [:range, -> { (1..2).extend(M) }],
  [:str_range, -> { ("a".."b").extend(M) }],
  [:sym_range, -> { (:a..:b).extend(M) }],
  [:dup_range, -> { (1..2).dup.extend(M).ok }],
  [:regexp, -> { /x/.extend(M) }],
  [:frz_cls, -> { Class.new.freeze.extend(M) }],
  [:int_ext, -> { 1.extend(M) }],
  [:flt_ext, -> { 1.5.extend(M) }],
  [:sym_ext, -> { :s.extend(M) }],
  [:nil_ext, -> { nil.extend(M).ok }],
  [:true_ext, -> { true.extend(M).ok }],
  [:false_ext, -> { false.extend(M).ok }],
  [:no_arg_obj, -> { Object.new.extend }],
  [:no_arg_sym, -> { :s.extend }],
  [:no_arg_frozen, -> { "lit".extend }],
  [:no_arg_cls, -> { Class.new.extend }],
  [:bad_arg_frz, -> { (1..2).extend(1) }],
  [:bad_arg_sym, -> { :s.extend(1) }],
  [:blk_ignored, -> { Object.new.extend(M) { 1 }.ok }],
  [:ext_obj_frz, -> { M.send(:extend_object, (1..2)) }],
  [:ext_obj_nil, -> { M.send(:extend_object, nil) }],
].each do |tag, fn|
  begin
    p [tag, :ok, fn.call]
  rescue Exception => e
    p [tag, e.class, e.message.sub(/0x[0-9a-f]+/, "0xX")]
  end
end
